#include "testserver.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {

#ifdef _WIN32
using Socket = SOCKET;
using SocketLength = int;
const Socket invalidSocket = INVALID_SOCKET;

void closeSocket(Socket s) { closesocket(s); }

void startSockets()
{
    static const int result = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data);
    }();
    if (result != 0) {
        throw std::runtime_error("WSAStartup failed");
    }
}
#else
using Socket = int;
using SocketLength = socklen_t;
const Socket invalidSocket = -1;

void closeSocket(Socket s) { close(s); }
void startSockets() {}
#endif

// Sending to a client that hung up must fail instead of raising SIGPIPE.
#ifdef MSG_NOSIGNAL
const int sendFlags = MSG_NOSIGNAL;
#else
const int sendFlags = 0;
#endif

Socket bindLocalPort(int& port)
{
    startSockets();
    const Socket s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == invalidSocket) {
        throw std::runtime_error("Could not create a socket");
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0; // let the system pick a free port
    SocketLength length = sizeof(address);
    auto* generic = reinterpret_cast<sockaddr*>(&address);
    if (bind(s, generic, length) != 0 || getsockname(s, generic, &length) != 0) {
        closeSocket(s);
        throw std::runtime_error("Could not bind to 127.0.0.1");
    }
    port = ntohs(address.sin_port);
    return s;
}

// Waits briefly, so callers can check for shutdown between calls.
bool readable(Socket s)
{
    fd_set set;
    FD_ZERO(&set);
    FD_SET(s, &set);
    timeval timeout{0, 20000};
    return select(static_cast<int>(s) + 1, &set, nullptr, nullptr, &timeout) > 0;
}

void sendAll(Socket s, const std::string& data)
{
    size_t sent = 0;
    while (sent < data.size()) {
        const auto count = send(s, data.data() + sent,
                                static_cast<int>(data.size() - sent), sendFlags);
        if (count <= 0) {
            return;
        }
        sent += static_cast<size_t>(count);
    }
}

TestServer::Request parseHead(const std::string& head)
{
    TestServer::Request request;
    std::istringstream lines(head);
    std::string line;
    std::getline(lines, line);
    std::istringstream(line) >> request.method >> request.path;

    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const auto colon = line.find(':');
        if (colon == std::string::npos) {
            continue;
        }
        std::string name = line.substr(0, colon);
        std::transform(name.begin(), name.end(), name.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const auto start = line.find_first_not_of(' ', colon + 1);
        request.headers[name] = start == std::string::npos ? "" : line.substr(start);
    }
    return request;
}

} // namespace

TestServer::TestServer(Handler handler) : handler_(std::move(handler))
{
    const Socket s = bindLocalPort(port_);
    if (listen(s, 16) != 0) {
        closeSocket(s);
        throw std::runtime_error("Could not listen on 127.0.0.1");
    }
    listener_ = static_cast<std::uintptr_t>(s);
    acceptor_ = std::thread([this] { acceptLoop(); });
}

TestServer::~TestServer()
{
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    changed_.notify_all();
    acceptor_.join();
    closeSocket(static_cast<Socket>(listener_));
}

std::string TestServer::url(const std::string& path) const
{
    return "http://127.0.0.1:" + std::to_string(port_) + path;
}

void TestServer::hold()
{
    std::lock_guard lock(mutex_);
    held_ = true;
}

void TestServer::release()
{
    {
        std::lock_guard lock(mutex_);
        held_ = false;
    }
    changed_.notify_all();
}

bool TestServer::waitForRequests(size_t count)
{
    std::unique_lock lock(mutex_);
    return changed_.wait_for(lock, std::chrono::seconds(10),
                             [&] { return requests_.size() >= count; });
}

std::vector<TestServer::Request> TestServer::requests() const
{
    std::lock_guard lock(mutex_);
    return requests_;
}

void TestServer::acceptLoop()
{
    const auto listener = static_cast<Socket>(listener_);
    while (!stopping_) {
        if (!readable(listener)) {
            continue;
        }
        const Socket client = accept(listener, nullptr, nullptr);
        if (client != invalidSocket) {
            connections_.emplace_back(
                [this, client] { serve(static_cast<std::uintptr_t>(client)); });
        }
    }
    for (auto& connection : connections_) {
        connection.join();
    }
}

void TestServer::serve(std::uintptr_t clientHandle)
{
    const auto client = static_cast<Socket>(clientHandle);
#ifdef SO_NOSIGPIPE
    const int on = 1;
    setsockopt(client, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif

    std::string data;
    // Reads until data holds at least size bytes, or a full head when size is 0.
    const auto readUntil = [&](size_t size) {
        while (size == 0 ? data.find("\r\n\r\n") == std::string::npos : data.size() < size) {
            if (stopping_) {
                return false;
            }
            if (!readable(client)) {
                continue;
            }
            char buffer[4096];
            const auto count = recv(client, buffer, sizeof(buffer), 0);
            if (count <= 0) {
                return false;
            }
            data.append(buffer, static_cast<size_t>(count));
        }
        return true;
    };

    if (readUntil(0)) {
        const auto bodyStart = data.find("\r\n\r\n") + 4;
        Request request = parseHead(data.substr(0, bodyStart));
        const auto length = request.headers.find("content-length");
        const size_t bodySize =
            length == request.headers.end() ? 0 : std::stoul(length->second);

        if (readUntil(bodyStart + bodySize)) {
            request.body = data.substr(bodyStart, bodySize);

            std::unique_lock lock(mutex_);
            requests_.push_back(request);
            changed_.notify_all();
            changed_.wait(lock, [this] { return !held_ || stopping_; });
            lock.unlock();

            sendAll(client, handler_(request));
        }
    }
    closeSocket(client);
}

std::string httpResponse(const std::string& status, const std::string& body,
                         const std::string& extraHeaders)
{
    return "HTTP/1.1 " + status + "\r\n" + extraHeaders +
           "Content-Length: " + std::to_string(body.size()) +
           "\r\nConnection: close\r\n\r\n" + body;
}

RefusedPort::RefusedPort() : socket_(static_cast<std::uintptr_t>(bindLocalPort(port_)))
{
#ifdef __APPLE__
    // macOS ignores connections to a bound port instead of refusing them, so the
    // port has to be closed. The system is unlikely to reuse it during a test.
    closeSocket(static_cast<Socket>(socket_));
#endif
}

RefusedPort::~RefusedPort()
{
#ifndef __APPLE__
    closeSocket(static_cast<Socket>(socket_));
#endif
}

std::string RefusedPort::url() const
{
    return "http://127.0.0.1:" + std::to_string(port_) + "/";
}
