#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// Minimal HTTP server for tests. Listens on 127.0.0.1 using a free port.
// Every connection gets its own thread and serves one request.
class TestServer {
public:
    struct Request {
        std::string method;
        std::string path;
        std::map<std::string, std::string> headers; // names are lower case
        std::string body;
    };

    // Returns the raw bytes to send. The connection is closed afterwards, so
    // promising more data than is returned simulates a dropped connection.
    using Handler = std::function<std::string(const Request&)>;

    explicit TestServer(Handler handler);
    ~TestServer();

    TestServer(const TestServer&) = delete;
    TestServer& operator=(const TestServer&) = delete;

    std::string url(const std::string& path) const;

    // Holds back every response until release() or destruction.
    void hold();
    void release();

    // Waits until the server has received count requests. False on timeout.
    bool waitForRequests(size_t count);

    std::vector<Request> requests() const;

private:
    void acceptLoop();
    void serve(std::uintptr_t client);

    Handler handler_;
    std::uintptr_t listener_;
    int port_ = 0;
    std::atomic<bool> stopping_{false};

    mutable std::mutex mutex_;
    std::condition_variable changed_;
    bool held_ = false;
    std::vector<Request> requests_;

    std::vector<std::thread> connections_; // used only by acceptLoop
    std::thread acceptor_;
};

// Builds a complete response. extraHeaders lines must each end in \r\n.
std::string httpResponse(const std::string& status, const std::string& body,
                         const std::string& extraHeaders = "");

// Owns a port that is reserved but not listening, so connections are refused.
class RefusedPort {
public:
    RefusedPort();
    ~RefusedPort();

    RefusedPort(const RefusedPort&) = delete;
    RefusedPort& operator=(const RefusedPort&) = delete;

    std::string url() const;

private:
    int port_ = 0; // set while initializing socket_, so it must come first
    std::uintptr_t socket_;
};
