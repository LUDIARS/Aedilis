#include "cernere/project_client.hpp"

#include <atomic>
#include <cstdint>
#include <exception>
#include <stdexcept>
#include <utility>

namespace aedilis::cernere {

namespace {

constexpr const char* kSocketPath = "/ws/project";
constexpr const char* kDisconnected = "cernere project WS disconnected";
constexpr const char* kClosed = "CernereProjectClient closed";

}

OpenWebSocket portus_web_socket() {
	return [](portus::EventLoop& loop, const std::string& url, const portus::WebSocketClientOptions& options) {
		return portus::connect_websocket(loop, url, options);
	};
}

std::string project_socket_url(std::string_view origin) {
	constexpr std::string_view kHttp = "http";
	std::string url = "ws";
	url += origin.substr(origin.starts_with(kHttp) ? kHttp.size() : 0);
	url += kSocketPath;
	return url;
}

std::string project_token(const http::HttpCall& call, const ProjectCredentials& credentials,
	const portus::FetchCancelFlag& cancel) {
	const portus::FetchResponse response = request_project_login(call, credentials, cancel);
	if (!response.ok()) {
		throw std::runtime_error("cernere project login failed: HTTP " + std::to_string(response.status));
	}
	const std::string token = response_json(response).at("accessToken").as_string();
	if (token.empty()) throw std::runtime_error("cernere project login response missing accessToken");
	return token;
}

// Everything but the members marked otherwise belongs to the loop thread. Workers and socket callbacks hold it by
// shared or weak pointer, so it may outlive the client until the last of them has finished.
class ProjectClient::Connection : public std::enable_shared_from_this<Connection> {
public:
	Connection(portus::EventLoop& loop, portus::ThreadPool& pool, ProjectCredentials credentials, portus::Logger log,
		std::chrono::milliseconds reconnect_delay, http::HttpCall call, OpenWebSocket open_socket)
		: loop_(loop),
		  pool_(pool),
		  credentials_(std::move(credentials)),
		  log_(std::move(log)),
		  reconnect_delay_(reconnect_delay),
		  call_(std::move(call)),
		  open_socket_(std::move(open_socket)) {}

	// Thread-safe.
	[[nodiscard]] ProjectRequests& requests() noexcept { return requests_; }

	// Thread-safe. The first attempt differs from a reconnection only in its log line.
	void start() {
		loop_.dispatch([self = shared_from_this()] { self->connect("connect 失敗 (起動時)"); });
	}

	// Thread-safe. Nothing is logged, sent or scheduled after this returns.
	void close() {
		cancelled_->store(true);
		loop_.dispatch_sync([this] { close_on_loop(); });
	}

private:
	void connect(const char* failure) {
		failure_ = failure;
		if (is_closed_) return;
		const bool accepted = pool_.submit([self = shared_from_this()] { self->sign_in(); });
		if (!accepted) connect_failed("worker queue full");
	}

	// On a worker. Hands the token or the failure back to the loop.
	void sign_in() {
		try {
			loop_.post([self = shared_from_this(), token = project_token(call_, credentials_, cancelled_)] {
				self->open_socket(token);
			});
		} catch (const std::exception& error) {
			loop_.post([self = shared_from_this(), message = std::string(error.what())] {
				self->connect_failed(message);
			});
		}
	}

	void open_socket(const std::string& token) {
		if (is_closed_) return;
		portus::WebSocketClientOptions options;
		options.protocols = {"bearer", token};
		try {
			socket_ = open_socket_(loop_, project_socket_url(credentials_.origin), options);
		} catch (const std::exception& error) {
			connect_failed(error.what());
			return;
		}
		is_open_ = false;
		const std::weak_ptr<Connection> weak = weak_from_this();
		socket_->on_open = [weak] {
			if (const auto self = weak.lock()) self->opened();
		};
		socket_->on_message = [weak](std::string_view data, bool is_binary) {
			const auto self = weak.lock();
			if (self && !is_binary) self->requests_.receive(data);
		};
		socket_->on_error = [weak](const std::string& message) {
			if (const auto self = weak.lock()) self->socket_error_ = message;
		};
		socket_->on_close = [weak](int code, std::string_view) {
			if (const auto self = weak.lock()) self->closed(code);
		};
	}

	void opened() {
		is_open_ = true;
		socket_error_.clear();
		requests_.open([socket = std::weak_ptr<portus::WebSocket>(socket_)](std::string_view text) {
			if (const auto open = socket.lock()) open->send(text);
		});
		log_.info("[aedilis] cernere project WS connected");
	}

	void closed(int code) {
		socket_.reset();
		const std::string error = std::exchange(socket_error_, {});
		const std::string code_text = "(code=" + std::to_string(code) + ")";
		if (!std::exchange(is_open_, false)) {
			connect_failed(error.empty() ? "cernere project WS closed before open " + code_text
				: "cernere project WS error: " + error);
			return;
		}
		requests_.close(kDisconnected);
		if (is_closed_) return;
		log_.warn("[aedilis] cernere project WS 切断 " + code_text + " — " + delay_text() + " 後に再接続");
		schedule_reconnect();
	}

	void connect_failed(const std::string& reason) {
		if (is_closed_) return;
		log_.warn(std::string("[aedilis] cernere project ") + failure_ + ": " + reason + " — " + delay_text()
			+ " 後に再試行");
		schedule_reconnect();
	}

	void schedule_reconnect() {
		if (reconnect_timer_ != 0) return;
		reconnect_timer_ = loop_.set_timer(static_cast<int>(reconnect_delay_.count()), [weak = weak_from_this()] {
			const auto self = weak.lock();
			if (!self) return;
			self->reconnect_timer_ = 0;
			self->connect("再接続失敗");
		});
	}

	void close_on_loop() {
		if (std::exchange(is_closed_, true)) return;
		if (reconnect_timer_ != 0) loop_.cancel_timer(std::exchange(reconnect_timer_, 0));
		requests_.close(kClosed);
		const std::shared_ptr<portus::WebSocket> socket = socket_;
		if (!socket) return;
		// The close frame is written at once; the loop is about to stop, so nobody could wait for the reply.
		socket->close();
		socket->terminate();
	}

	[[nodiscard]] std::string delay_text() const { return std::to_string(reconnect_delay_.count()) + "ms"; }

	portus::EventLoop& loop_;
	portus::ThreadPool& pool_;
	const ProjectCredentials credentials_;			// read by workers too
	const portus::Logger log_;
	const std::chrono::milliseconds reconnect_delay_;
	const http::HttpCall call_;						// used by workers
	const OpenWebSocket open_socket_;
	const std::shared_ptr<std::atomic<bool>> cancelled_ = std::make_shared<std::atomic<bool>>(false);	// any thread
	ProjectRequests requests_;						// any thread

	std::shared_ptr<portus::WebSocket> socket_;		// from the attempt until on_close
	std::string socket_error_;						// the last on_error of an attempt
	const char* failure_ = "";						// how the log names a failure of the current attempt
	std::uint64_t reconnect_timer_ = 0;
	bool is_open_ = false;
	bool is_closed_ = false;
};

ProjectClient::ProjectClient(portus::EventLoop& loop, portus::ThreadPool& pool, ProjectCredentials credentials,
	portus::Logger log, ProjectClientTiming timing, http::HttpCall call, OpenWebSocket open_socket)
	: connection_(std::make_shared<Connection>(loop, pool, std::move(credentials), std::move(log),
		  timing.reconnect_delay, std::move(call), std::move(open_socket))),
	  request_timeout_(timing.request_timeout) {}

ProjectClient::~ProjectClient() {
	close();
}

void ProjectClient::start() {
	connection_->start();
}

void ProjectClient::close() {
	connection_->close();
}

portus::Json ProjectClient::request(std::string_view module, std::string_view action, const portus::Json& payload) {
	return connection_->requests().request(module, action, payload, request_timeout_);
}

}
