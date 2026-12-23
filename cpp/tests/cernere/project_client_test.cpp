// The standing connection to Cernere over a loopback WebSocket (auth.md §4.3, §9.3). The sign-in is a function.
// Portus' server does not choose a subprotocol, so the test opens the socket without one and checks what the client
// asked for.
#include "cernere/project_client.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "support/memory_log_sink.hpp"
#include "support/test.hpp"
#include "support/wait.hpp"

namespace {

using namespace aedilis::cernere;
using aedilis::testing::wait_until;
using portus::Json;

constexpr std::chrono::milliseconds kShort{50};
constexpr const char* kOrigin = "http://127.0.0.1:8080";
const ProjectCredentials kCredentials{.origin = kOrigin, .client_id = "aedilis", .client_secret = "s3cret"};

portus::FetchResponse response(int status, std::string body) {
	portus::FetchResponse result;
	result.status = status;
	result.body = std::move(body);
	return result;
}

// Cernere's WebSocket end. Answers every request with its own payload and keeps the open sockets.
class SocketServer {
public:
	SocketServer() : server_(loop_.loop()) {
		server_.on_connection = [this](const std::shared_ptr<portus::WebSocket>& socket, const portus::RequestHead&) {
			socket->on_message = [this, raw = socket.get()](std::string_view text, bool) { received(*raw, text); };
			const std::scoped_lock lock(mutex_);
			sockets_.push_back(socket);
		};
		loop_.loop().dispatch_sync([this] { port_ = server_.listen(0); });
	}
	~SocketServer() {
		// The sockets belong to the loop, so they go before it.
		loop_.loop().dispatch_sync([this] {
			server_.close();
			sockets_.clear();
		});
	}
	SocketServer(const SocketServer&) = delete;
	SocketServer& operator=(const SocketServer&) = delete;

	[[nodiscard]] std::string url() const { return "ws://127.0.0.1:" + std::to_string(port_); }
	[[nodiscard]] std::size_t connections() const {
		const std::scoped_lock lock(mutex_);
		return sockets_.size();
	}
	[[nodiscard]] std::vector<std::string> messages() const {
		const std::scoped_lock lock(mutex_);
		return messages_;
	}
	[[nodiscard]] std::shared_ptr<portus::WebSocket> last_socket() const {
		const std::scoped_lock lock(mutex_);
		return sockets_.back();
	}
	void stop_answering() {
		const std::scoped_lock lock(mutex_);
		is_silent_ = true;
	}

private:
	void received(portus::WebSocket& socket, std::string_view text) {
		const Json message = Json::parse(text);
		const std::scoped_lock lock(mutex_);
		messages_.emplace_back(text);
		if (is_silent_ || message.at("type").as_string() != "module_request") return;
		socket.send(Json::object({{"type", "module_response"}, {"request_id", message.at("request_id")},
			{"payload", message.at("payload")}}).dump());
	}

	mutable std::mutex mutex_;
	std::vector<std::shared_ptr<portus::WebSocket>> sockets_;
	std::vector<std::string> messages_;
	bool is_silent_ = false;
	int port_ = 0;
	portus::LoopThread loop_;
	portus::WebSocketServer server_;
};

class ClientUnderTest {
public:
	explicit ClientUnderTest(std::function<portus::FetchResponse()> login = [] {
		return response(200, R"({"accessToken":"tok-xyz"})");
	})
		: client_(loop_.loop(), workers_, kCredentials, portus::Logger("app", portus::LogLevel::Debug, {sink_}),
			  {.reconnect_delay = kShort, .request_timeout = std::chrono::seconds(5)},
			  [login = std::move(login)](const std::string&, const portus::FetchRequest&) { return login(); },
			  [this](portus::EventLoop& loop, const std::string& url, const portus::WebSocketClientOptions& options) {
				  const std::scoped_lock lock(mutex_);
				  asked_url_ = url;
				  asked_protocols_ = options.protocols;
				  ++attempts_;
				  return portus::connect_websocket(loop, server.url(), portus::WebSocketClientOptions{});
			  }) {}

	[[nodiscard]] ProjectClient& client() { return client_; }
	[[nodiscard]] bool connect() {
		client_.start();
		return wait_until([this] { return has_logged("[aedilis] cernere project WS connected"); });
	}
	[[nodiscard]] bool has_logged(std::string_view text) const { return count_logged(text) > 0; }
	[[nodiscard]] std::ptrdiff_t count_logged(std::string_view text) const {
		return std::ranges::count_if(sink_->records(),
			[text](const portus::LogRecord& record) { return record.msg.contains(text); });
	}
	[[nodiscard]] std::string asked_url() const {
		const std::scoped_lock lock(mutex_);
		return asked_url_;
	}
	[[nodiscard]] std::vector<std::string> asked_protocols() const {
		const std::scoped_lock lock(mutex_);
		return asked_protocols_;
	}
	[[nodiscard]] int attempts() const {
		const std::scoped_lock lock(mutex_);
		return attempts_;
	}

	SocketServer server;

private:
	mutable std::mutex mutex_;
	std::string asked_url_;
	std::vector<std::string> asked_protocols_;
	int attempts_ = 0;
	const std::shared_ptr<aedilis::testing::MemoryLogSink> sink_ = std::make_shared<aedilis::testing::MemoryLogSink>();
	portus::LoopThread loop_;
	portus::ThreadPool workers_{1};
	ProjectClient client_;
};

Json user_payload() {
	return Json::object({{"userId", "user-42"}});
}

}

AEDILIS_TEST(project_token_comes_from_the_credentials_grant) {
	std::string url;
	portus::FetchRequest sent;
	const std::string token = project_token(
		[&](const std::string& called, const portus::FetchRequest& request) {
			url = called;
			sent = request;
			return response(200, R"({"accessToken":"tok-xyz"})");
		},
		kCredentials, nullptr);
	CHECK(token == "tok-xyz");
	CHECK(url == "http://127.0.0.1:8080/api/auth/login");
	CHECK(sent.method == "POST");
	CHECK(sent.body == R"({"grant_type":"project_credentials","client_id":"aedilis","client_secret":"s3cret"})");
}

AEDILIS_TEST(refused_project_sign_in_is_a_failure) {
	const auto answering = [](int status, std::string body) {
		return [status, body = std::move(body)](const std::string&, const portus::FetchRequest&) {
			return response(status, body);
		};
	};
	CHECK_THROWS_MESSAGE(project_token(answering(401, "{}"), kCredentials, nullptr), std::runtime_error,
		"cernere project login failed: HTTP 401");
	CHECK_THROWS_MESSAGE(project_token(answering(200, "{}"), kCredentials, nullptr), std::runtime_error,
		"cernere project login response missing accessToken");
}

AEDILIS_TEST(project_socket_url_follows_the_origin) {
	CHECK(project_socket_url("http://127.0.0.1:8080") == "ws://127.0.0.1:8080/ws/project");
	CHECK(project_socket_url("https://cernere.example.com") == "wss://cernere.example.com/ws/project");
}

AEDILIS_TEST(project_client_connects_with_its_token_and_answers_requests) {
	ClientUnderTest under_test;
	CHECK(under_test.connect());
	CHECK(under_test.asked_url() == "ws://127.0.0.1:8080/ws/project");
	CHECK(under_test.asked_protocols() == std::vector<std::string>({"bearer", "tok-xyz"}));
	const Json answer = under_test.client().request("managed_project", "get_user_data", user_payload());
	CHECK(answer.dump() == user_payload().dump());
	under_test.server.last_socket()->send(R"({"type":"ping","ts":123456})");
	CHECK(wait_until([&] {
		return std::ranges::contains(under_test.server.messages(), R"({"type":"pong","ts":123456})");
	}));
}

AEDILIS_TEST(project_client_without_a_connection_refuses_requests) {
	ClientUnderTest under_test;
	CHECK_THROWS_MESSAGE(under_test.client().request("m", "a", Json::object()), ProjectRequestError,
		"cernere project WS is not connected");
}

AEDILIS_TEST(project_client_reconnects_after_a_loss) {
	ClientUnderTest under_test;
	CHECK(under_test.connect());
	under_test.server.stop_answering();
	std::future<Json> waiting = std::async(std::launch::async,
		[&under_test] { return under_test.client().request("m", "a", user_payload()); });
	CHECK(wait_until([&] { return !under_test.server.messages().empty(); }));
	under_test.server.last_socket()->terminate();
	CHECK_THROWS_MESSAGE(waiting.get(), ProjectRequestError, "cernere project WS disconnected");
	CHECK(wait_until([&] { return under_test.server.connections() == 2; }));
	CHECK(wait_until([&] { return under_test.count_logged("[aedilis] cernere project WS connected") == 2; }));
	CHECK(under_test.has_logged("[aedilis] cernere project WS 切断 (code=1006) — 50ms 後に再接続"));
}

AEDILIS_TEST(project_client_keeps_trying_to_sign_in) {
	ClientUnderTest under_test([] { return response(401, "{}"); });
	under_test.client().start();
	CHECK(wait_until([&] {
		return under_test.has_logged("[aedilis] cernere project connect 失敗 (起動時): "
			"cernere project login failed: HTTP 401 — 50ms 後に再試行");
	}));
	CHECK(wait_until([&] {
		return under_test.has_logged("[aedilis] cernere project 再接続失敗: "
			"cernere project login failed: HTTP 401 — 50ms 後に再試行");
	}));
	CHECK(under_test.attempts() == 0);
}

AEDILIS_TEST(closed_project_client_does_not_come_back) {
	ClientUnderTest under_test;
	CHECK(under_test.connect());
	under_test.server.stop_answering();
	std::future<Json> waiting = std::async(std::launch::async,
		[&under_test] { return under_test.client().request("m", "a", user_payload()); });
	CHECK(wait_until([&] { return !under_test.server.messages().empty(); }));
	under_test.client().close();
	CHECK_THROWS_MESSAGE(waiting.get(), ProjectRequestError, "CernereProjectClient closed");
	CHECK(!wait_until([&] { return under_test.attempts() > 1; }, 4 * kShort));
	CHECK(!under_test.has_logged("切断"));
}
