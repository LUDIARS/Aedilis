#include "cernere/project_requests.hpp"

#include <exception>
#include <utility>

#include "http/external_json.hpp"
#include "portus/util.hpp"
#include "portus/ws.hpp"

namespace aedilis::cernere {

namespace {

constexpr http::JsonLimits kMessageLimits{
	.max_bytes = portus::kDefaultMaxPayload, .max_values = 65536, .max_depth = 32};

std::string pong(const portus::Json& ping) {
	portus::Json message = portus::Json::object({{"type", "pong"}});
	if (const portus::Json* const ts = ping.find("ts")) message.set("ts", *ts);
	return message.dump();
}

std::string failure_text(const portus::Json& message) {
	const portus::Json& type = message.at("type");
	if (type.as_string() != "error") {
		return "unexpected cernere WS response type: " + (type.is_string() ? type.as_string() : type.dump());
	}
	const portus::Json& text = message.at("message");
	return text.is_string() ? text.as_string() : "cernere module_request failed";
}

}

void ProjectRequests::open(Send send) {
	const std::scoped_lock lock(mutex_);
	send_ = std::move(send);
}

void ProjectRequests::close(const std::string& reason) {
	Waiting abandoned;
	{
		const std::scoped_lock lock(mutex_);
		send_ = nullptr;
		abandoned.swap(waiting_);
	}
	for (auto& [request_id, answer] : abandoned) {
		answer.set_exception(std::make_exception_ptr(ProjectRequestError(reason)));
	}
}

portus::Json ProjectRequests::request(std::string_view module, std::string_view action, const portus::Json& payload,
	std::chrono::milliseconds timeout) {
	std::string request_id;
	std::future<portus::Json> answer;
	Send send;
	{
		const std::scoped_lock lock(mutex_);
		if (!send_) throw ProjectRequestError("cernere project WS is not connected");
		send = send_;
		request_id = "aedilis-" + std::to_string(portus::now_ms()) + "-" + std::to_string(next_sequence_++);
		answer = waiting_[request_id].get_future();
	}
	// Outside the lock: sending may find the connection broken and come back through close().
	send(portus::Json::object({
		{"type", "module_request"},
		{"request_id", request_id},
		{"module", module},
		{"action", action},
		{"payload", payload},
	}).dump());
	if (answer.wait_for(timeout) != std::future_status::ready) {
		const std::scoped_lock lock(mutex_);
		// Not waiting any more means that the answer arrived just now.
		if (waiting_.erase(request_id) > 0) {
			throw ProjectRequestError(
				"cernere module_request timed out: " + std::string(module) + "." + std::string(action));
		}
	}
	return answer.get();
}

void ProjectRequests::receive(std::string_view text) {
	portus::Json message;
	try {
		message = http::parse_external_json(text, kMessageLimits);
	} catch (const portus::JsonError&) {
		return;
	}
	if (message.at("type").as_string() == "ping") {
		if (const Send send = current_send()) send(pong(message));
		return;
	}
	finish(message.at("request_id").as_string(), message);
}

ProjectRequests::Send ProjectRequests::current_send() {
	const std::scoped_lock lock(mutex_);
	return send_;
}

void ProjectRequests::finish(const std::string& request_id, const portus::Json& message) {
	std::promise<portus::Json> answer;
	{
		const std::scoped_lock lock(mutex_);
		const auto found = waiting_.find(request_id);
		if (found == waiting_.end()) return;
		answer = std::move(found->second);
		waiting_.erase(found);
	}
	if (message.at("type").as_string() == "module_response") {
		const portus::Json& payload = message.at("payload");
		answer.set_value(payload.is_null() ? portus::Json::object() : payload);
	} else {
		answer.set_exception(std::make_exception_ptr(ProjectRequestError(failure_text(message))));
	}
}

}
