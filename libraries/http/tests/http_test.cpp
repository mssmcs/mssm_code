#include "http.h"
#include "testserver.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <future>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>

using mssm::HttpClient;
using mssm::HttpResult;

namespace {

const std::string cancelledError = "Request cancelled";

std::string okResponse(const TestServer::Request&)
{
    return httpResponse("200 OK", "ok");
}

// Responds with the request path, so results can be matched to requests.
std::string echoPath(const TestServer::Request& request)
{
    return httpResponse("200 OK", request.path);
}

class Http : public testing::Test {
protected:
    // Keep requests local even when the machine is configured to use a proxy.
    static void SetUpTestSuite()
    {
#ifdef _WIN32
        _putenv_s("no_proxy", "127.0.0.1");
#else
        setenv("no_proxy", "127.0.0.1", 1);
#endif
    }
};

using HttpGet = Http;
using HttpPost = Http;
using HttpFailure = Http;
using HttpRequestResult = Http;
using HttpQueue = Http;
using HttpCancel = Http;

} // namespace

TEST_F(HttpGet, ReturnsStatusAndBody)
{
    TestServer server([](const auto&) { return httpResponse("200 OK", "hello"); });
    HttpClient client;

    const HttpResult result = client.get(server.url("/greeting?name=a")).wait();

    EXPECT_EQ(result.status, 200);
    EXPECT_EQ(result.body, "hello");
    EXPECT_EQ(result.error, "");
    ASSERT_EQ(server.requests().size(), 1u);
    EXPECT_EQ(server.requests()[0].method, "GET");
    EXPECT_EQ(server.requests()[0].path, "/greeting?name=a");
}

TEST_F(HttpGet, EmptyBody)
{
    TestServer server([](const auto&) { return httpResponse("200 OK", ""); });
    HttpClient client;

    const HttpResult result = client.get(server.url("/")).wait();

    EXPECT_EQ(result.status, 200);
    EXPECT_EQ(result.body, "");
    EXPECT_EQ(result.error, "");
}

TEST_F(HttpGet, BinaryBodyIsUnchanged)
{
    // Large enough to arrive in several pieces, and includes null bytes.
    std::string body;
    for (int i = 0; i < 200000; i++) {
        body.push_back(static_cast<char>(i % 256));
    }
    TestServer server([&](const auto&) { return httpResponse("200 OK", body); });
    HttpClient client;

    const HttpResult result = client.get(server.url("/")).wait();

    EXPECT_EQ(result.status, 200);
    EXPECT_TRUE(result.body == body); // avoids printing the body on failure
    EXPECT_EQ(result.error, "");
}

TEST_F(HttpGet, HttpErrorStatusIsNotATransferError)
{
    TestServer server([](const TestServer::Request& request) {
        return request.path == "/missing"
            ? httpResponse("404 Not Found", "no such page")
            : httpResponse("500 Internal Server Error", "broken");
    });
    HttpClient client;

    const HttpResult missing = client.get(server.url("/missing")).wait();
    EXPECT_EQ(missing.status, 404);
    EXPECT_EQ(missing.body, "no such page");
    EXPECT_EQ(missing.error, "");

    const HttpResult broken = client.get(server.url("/broken")).wait();
    EXPECT_EQ(broken.status, 500);
    EXPECT_EQ(broken.body, "broken");
    EXPECT_EQ(broken.error, "");
}

TEST_F(HttpGet, RedirectIsReturnedNotFollowed)
{
    TestServer server([](const auto&) {
        return httpResponse("302 Found", "moved", "Location: /target\r\n");
    });
    HttpClient client;

    const HttpResult result = client.get(server.url("/start")).wait();

    EXPECT_EQ(result.status, 302);
    EXPECT_EQ(result.body, "moved");
    EXPECT_EQ(result.error, "");
    EXPECT_EQ(server.requests().size(), 1u);
}

TEST_F(HttpPost, SendsBodyWithDefaultContentType)
{
    TestServer server(okResponse);
    HttpClient client;
    const std::string body("line 1\r\nline 2\0end", 18);

    const HttpResult result = client.post(server.url("/submit"), body).wait();

    EXPECT_EQ(result.status, 200);
    EXPECT_EQ(result.body, "ok");
    ASSERT_EQ(server.requests().size(), 1u);
    const auto request = server.requests()[0];
    EXPECT_EQ(request.method, "POST");
    EXPECT_EQ(request.path, "/submit");
    EXPECT_EQ(request.body, body);
    ASSERT_EQ(request.headers.count("content-type"), 1u);
    EXPECT_EQ(request.headers.at("content-type"), "text/plain");
}

TEST_F(HttpPost, SendsEmptyBody)
{
    TestServer server(okResponse);
    HttpClient client;

    const HttpResult result = client.post(server.url("/"), "").wait();

    EXPECT_EQ(result.status, 200);
    ASSERT_EQ(server.requests().size(), 1u);
    EXPECT_EQ(server.requests()[0].method, "POST");
    EXPECT_EQ(server.requests()[0].body, "");
}

TEST_F(HttpPost, SendsCustomContentType)
{
    TestServer server(okResponse);
    HttpClient client;

    client.post(server.url("/"), "{}", "application/json").wait();

    ASSERT_EQ(server.requests().size(), 1u);
    const auto request = server.requests()[0];
    ASSERT_EQ(request.headers.count("content-type"), 1u);
    EXPECT_EQ(request.headers.at("content-type"), "application/json");
}

TEST_F(HttpPost, EmptyContentTypeOmitsHeader)
{
    TestServer server(okResponse);
    HttpClient client;

    client.post(server.url("/"), "data", "").wait();

    ASSERT_EQ(server.requests().size(), 1u);
    EXPECT_EQ(server.requests()[0].headers.count("content-type"), 0u);
    EXPECT_EQ(server.requests()[0].body, "data");
}

TEST_F(HttpPost, LineBreakInContentTypeThrows)
{
    TestServer server(okResponse);
    HttpClient client;

    EXPECT_THROW(client.post(server.url("/"), "", "text/plain\r\nX-Injected: 1"),
                 std::invalid_argument);
    EXPECT_THROW(client.post(server.url("/"), "", "text/plain\n"), std::invalid_argument);
    EXPECT_EQ(server.requests().size(), 0u);
}

TEST_F(HttpFailure, RefusedConnectionSetsError)
{
    RefusedPort port;
    HttpClient client;

    const auto start = std::chrono::steady_clock::now();
    const HttpResult result = client.get(port.url()).wait();
    const auto elapsed = std::chrono::steady_clock::now() - start;

    EXPECT_EQ(result.status, 0);
    EXPECT_EQ(result.body, "");
    EXPECT_NE(result.error, "");
    // A refusal is reported right away, not after the 15-second timeout.
    EXPECT_LT(elapsed, std::chrono::seconds(10));
}

TEST_F(HttpFailure, DroppedConnectionSetsError)
{
    TestServer server([](const auto&) {
        return std::string("HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\npartial");
    });
    HttpClient client;

    const HttpResult result = client.get(server.url("/")).wait();

    // The status and the part that arrived are still reported.
    EXPECT_EQ(result.status, 200);
    EXPECT_EQ(result.body, "partial");
    EXPECT_NE(result.error, "");
}

TEST_F(HttpFailure, OtherProtocolsAreRejected)
{
    HttpClient client;

    // This source file exists, so only the protocol check can make this fail.
    const HttpResult result = client.get(std::string("file://") + __FILE__).wait();

    EXPECT_EQ(result.status, 0);
    EXPECT_EQ(result.body, "");
    EXPECT_NE(result.error, "");
}

TEST_F(HttpFailure, ClientStillWorksAfterFailure)
{
    TestServer server(okResponse); // first, so it cannot be given the refused port
    RefusedPort port;
    HttpClient client;

    EXPECT_NE(client.get(port.url()).wait().error, "");
    EXPECT_EQ(client.get(server.url("/")).wait().status, 200);
}

TEST_F(HttpRequestResult, TakeResultIsEmptyUntilCompleteAndWorksOnce)
{
    TestServer server(okResponse);
    server.hold();
    HttpClient client;

    auto request = client.get(server.url("/"));
    ASSERT_TRUE(server.waitForRequests(1));
    EXPECT_FALSE(request.takeResult().has_value());

    server.release();
    std::optional<HttpResult> result;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!result && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        result = request.takeResult();
    }

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->status, 200);
    EXPECT_EQ(result->body, "ok");
    EXPECT_FALSE(request.takeResult().has_value());
}

TEST_F(HttpRequestResult, WaitingTwiceThrows)
{
    TestServer server(okResponse);
    HttpClient client;

    auto request = client.get(server.url("/"));
    EXPECT_EQ(request.wait().status, 200);

    EXPECT_THROW(request.wait(), std::future_error);
}

TEST_F(HttpQueue, RunsOneRequestAtATimeInOrder)
{
    TestServer server(echoPath);
    server.hold();
    HttpClient client;

    auto first = client.get(server.url("/1"));
    auto second = client.get(server.url("/2"));
    auto third = client.get(server.url("/3"));

    // Give the later requests a chance to arrive early, which would be a bug.
    ASSERT_TRUE(server.waitForRequests(1));
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_EQ(server.requests().size(), 1u);

    server.release();
    EXPECT_EQ(first.wait().body, "/1");
    EXPECT_EQ(second.wait().body, "/2");
    EXPECT_EQ(third.wait().body, "/3");

    const auto requests = server.requests();
    ASSERT_EQ(requests.size(), 3u);
    EXPECT_EQ(requests[0].path, "/1");
    EXPECT_EQ(requests[1].path, "/2");
    EXPECT_EQ(requests[2].path, "/3");
}

// In the tests below the server never responds, so a cancellation that does not
// work shows up as a timeout error instead of cancelledError.

TEST_F(HttpCancel, ActiveRequest)
{
    TestServer server(okResponse);
    server.hold();
    HttpClient client;

    auto request = client.get(server.url("/"));
    ASSERT_TRUE(server.waitForRequests(1));
    request.cancel();

    const HttpResult result = request.wait();
    EXPECT_EQ(result.status, 0);
    EXPECT_EQ(result.body, "");
    EXPECT_EQ(result.error, cancelledError);
}

TEST_F(HttpCancel, QueuedRequestIsNeverSent)
{
    TestServer server(echoPath);
    server.hold();
    HttpClient client;

    auto active = client.get(server.url("/active"));
    auto queued = client.get(server.url("/queued"));
    ASSERT_TRUE(server.waitForRequests(1));
    queued.cancel();
    server.release();

    EXPECT_EQ(active.wait().body, "/active");
    EXPECT_EQ(queued.wait().error, cancelledError);
    EXPECT_EQ(server.requests().size(), 1u);
}

TEST_F(HttpCancel, CompletedResultIsKept)
{
    TestServer server(echoPath);
    HttpClient client;

    auto first = client.get(server.url("/1"));
    // Requests run in order, so the first is complete once the second is.
    client.get(server.url("/2")).wait();
    first.cancel();

    const HttpResult result = first.wait();
    EXPECT_EQ(result.status, 200);
    EXPECT_EQ(result.body, "/1");
    EXPECT_EQ(result.error, "");
}

TEST_F(HttpCancel, DestroyingClientCancelsEverything)
{
    TestServer server(okResponse);
    server.hold();
    auto client = std::make_unique<HttpClient>();

    auto active = client->get(server.url("/active"));
    auto queued = client->get(server.url("/queued"));
    ASSERT_TRUE(server.waitForRequests(1));
    client.reset();

    // Results outlive the client and are ready as soon as it is gone.
    const auto activeResult = active.takeResult();
    const auto queuedResult = queued.takeResult();
    ASSERT_TRUE(activeResult.has_value());
    ASSERT_TRUE(queuedResult.has_value());
    EXPECT_EQ(activeResult->error, cancelledError);
    EXPECT_EQ(queuedResult->error, cancelledError);
    EXPECT_EQ(server.requests().size(), 1u);
}
