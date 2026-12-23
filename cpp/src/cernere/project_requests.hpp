#pragma once
// Requests and answers over one open project connection (auth.md §4.3). The connection itself is ProjectClient's.
#include <chrono>
#include <cstdint>
#include <functional>
#include <future>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>

#include "portus/json.hpp"

namespace aedilis::cernere {

// A module request that got no usable answer. The message is Cernere's own error text, or one of the fixed
// sentences of Node's client.
class ProjectRequestError : public std::runtime_error {
public:
	using std::runtime_error::runtime_error;
};

// What the areas that ask Cernere depend on; ProjectClient::request in the service. Blocks: call it from a worker
// thread. Throws ProjectRequestError. An answer whose payload is null or missing is returned as {}.
using ProjectRequest = std::function<portus::Json(std::string_view module, std::string_view action,
	const portus::Json& payload)>;

// Thread-safety: thread-safe. request() must not be called from the thread that calls receive().
class ProjectRequests {
public:
	using Send = std::function<void(std::string_view text)>;

	// The connection is open; send writes one text message to it.
	void open(Send send);

	// The connection is gone: every waiting request fails with reason and later ones fail at once.
	void close(const std::string& reason);

	// Send a module_request and wait for its answer. Throws ProjectRequestError when there is no connection, the
	// connection closes, Cernere answers with an error, or timeout passes. A later answer is then ignored.
	[[nodiscard]] portus::Json request(std::string_view module, std::string_view action, const portus::Json& payload,
		std::chrono::milliseconds timeout);

	// Handle one text message: answer a ping, or finish the request it belongs to. Anything else is ignored.
	void receive(std::string_view text);

private:
	using Waiting = std::map<std::string, std::promise<portus::Json>, std::less<>>;

	[[nodiscard]] Send current_send();
	void finish(const std::string& request_id, const portus::Json& message);

	std::mutex mutex_;
	Send send_;			// empty while there is no connection
	Waiting waiting_;
	std::uint64_t next_sequence_ = 0;
};

}
