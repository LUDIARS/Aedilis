#pragma once
// Aedilis' standing connection to Cernere as a project: sign in, open /ws/project, reconnect after a loss
// (CernereProjectClient, auth.md §4.3).
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "cernere/authority_http.hpp"
#include "cernere/project_requests.hpp"
#include "http/http_call.hpp"
#include "portus/event_loop.hpp"
#include "portus/log.hpp"
#include "portus/thread_pool.hpp"
#include "portus/ws.hpp"

namespace aedilis::cernere {

struct ProjectClientTiming {
	std::chrono::milliseconds reconnect_delay{5000};
	std::chrono::milliseconds request_timeout{10000};
};

// Opens a WebSocket; callbacks are set on the returned socket on the loop thread. Replaced in tests.
using OpenWebSocket = std::function<std::shared_ptr<portus::WebSocket>(portus::EventLoop& loop,
	const std::string& url, const portus::WebSocketClientOptions& options)>;
[[nodiscard]] OpenWebSocket portus_web_socket();

// "ws://<host>/ws/project" for an http origin, "wss://…" for https.
[[nodiscard]] std::string project_socket_url(std::string_view origin);

// The token of a project sign-in. Throws std::runtime_error with Node's wording, portus::FetchError or
// portus::JsonError; no message carries the secret or the token.
[[nodiscard]] std::string project_token(const http::HttpCall& call, const ProjectCredentials& credentials,
	const portus::FetchCancelFlag& cancel);

// Thread-safety: thread-safe, except that request() must not be called from the loop thread.
// loop and pool must outlive this object; the sign-in runs on a worker of pool.
class ProjectClient {
public:
	ProjectClient(portus::EventLoop& loop, portus::ThreadPool& pool, ProjectCredentials credentials,
		portus::Logger log, ProjectClientTiming timing = {}, http::HttpCall call = &portus::fetch,
		OpenWebSocket open_socket = portus_web_socket());
	~ProjectClient();	// close()
	ProjectClient(const ProjectClient&) = delete;
	ProjectClient& operator=(const ProjectClient&) = delete;

	// Connect in the background and keep trying every reconnect_delay. A failure is logged and does not stop the
	// service. Call once.
	void start();

	// Fail the waiting requests with "CernereProjectClient closed", close the connection and stop reconnecting.
	void close();

	// See ProjectRequest.
	[[nodiscard]] portus::Json request(std::string_view module, std::string_view action,
		const portus::Json& payload);

private:
	class Connection;
	std::shared_ptr<Connection> connection_;
	std::chrono::milliseconds request_timeout_;
};

}
