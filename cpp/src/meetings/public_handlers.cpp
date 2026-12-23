#include "meetings/public_handlers.hpp"

#include "http/node_reply.hpp"
#include "meetings/facility_check.hpp"

namespace aedilis::meetings {

portus::Reply get_public_settings(const MeetingServices& services, MeetingRequest&) {
	const MeetingConfig& config = services.config;
	return http::json_reply(portus::Json::object({
		{"publicUrl", config.public_origin},
		{"googleClientId", config.google_client_id},
		{"discordEnabled", config.sends_notices},
		{"cernereUrl", config.cernere_public_url},
		{"cernereClientId", config.cernere_client_id},
	}));
}

portus::Reply get_public_facilities(const MeetingServices& services, MeetingRequest&) {
	return http::json_reply(portus::Json::object({{"items", public_facilities(*services.facilities)}}));
}

}
