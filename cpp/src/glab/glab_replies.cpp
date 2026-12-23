#include "glab/glab_replies.hpp"

#include <exception>
#include <string>

#include "glab/delegated_call.hpp"
#include "http/node_reply.hpp"
#include "meetings/failure_name.hpp"
#include "meetings/meeting_refusal.hpp"
#include "portus/json.hpp"

namespace aedilis::glab {

portus::Reply refusal_reply(int status, std::string_view error) {
	return http::json_reply(portus::Json::object({{"error", error}}), status,
		{{"Cache-Control", "private, no-store"}});
}

portus::Reply unclassified_reply() {
	return refusal_reply(403, "unclassified_glab_operation");
}

portus::Reply ended_reply(int status) {
	return refusal_reply(status, "delegated_request_ended_or_invalid");
}

portus::Reply reply_of(const std::function<portus::Reply()>& work, std::string_view unconfirmed,
	const portus::Logger& log) {
	try {
		return work();
	} catch (const DelegationEnded&) {
		throw;
	} catch (const meetings::MeetingRefusal& refusal) {
		return refusal_reply(refusal.status(), refusal.what());
	} catch (const std::exception& error) {
		log.error("[glab] " + std::string(unconfirmed) + " " + std::string(meetings::failure_name(error)));
		return refusal_reply(503, unconfirmed);
	}
}

}
