#include "meet/oauth_handlers.hpp"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "http/node_reply.hpp"
#include "http/request_body.hpp"
#include "meet/authorization_target.hpp"
#include "meet/organizer_store.hpp"
#include "meetings/body_fields.hpp"
#include "meetings/meeting_refusal.hpp"

namespace aedilis::meet {

namespace {

constexpr int kFound = 302;

// The organizations the caller represents, with the state of their hosts.
portus::Json organizations_of(const MeetServices& services, const MeetCaller& caller) {
	portus::Json out = portus::Json::array();
	for (const booking_access::BookingGroup& group :
		caller.glab_groups.value_or(std::vector<booking_access::BookingGroup>())) {
		if (group.kind != booking_access::GroupKind::Organization || !group.is_representative) continue;
		const std::optional<std::string> organizer = find_organization_organizer(*services.database, group.id);
		out.push_back(portus::Json::object({
			{"id", group.id},
			{"name", group.name},
			{"organizerConnected", organizer.has_value()},
			{"isOrganizer", organizer == caller.identity.user_id},
		}));
	}
	return out;
}

portus::Reply url_reply(std::string url) {
	return http::json_reply(portus::Json::object({{"url", std::move(url)}}));
}

}

portus::Reply get_status(const MeetServices& services, MeetRequest& request) {
	const portus::Json token = services.google_tokens->get(request.user_id());
	const portus::Json& account = token.at("metadata");
	const portus::Json& email = account.at("email");
	const std::optional<std::string> organizer = find_main_organizer(*services.database);
	portus::Json status = portus::Json::object({
		{"configured", services.config.is_configured()},
		{"isAdmin", request.caller.identity.is_admin},
		{"organizerConnected", organizer.has_value()},
		{"isOrganizer", organizer == request.user_id()},
		{"organizations", organizations_of(services, request.caller)},
		{"googleConnected", http::is_truthy(account.at("emailVerified"))},
		{"email", http::is_truthy(email) ? email : portus::Json()},
	});
	request.operation.assert_current();
	return http::json_reply(status);
}

portus::Reply post_oauth_start(const MeetServices& services, MeetRequest& request) {
	const portus::Json input = meetings::object_body(request.ctx);
	const bool is_from_glab = request.caller.is_from_glab();
	const AuthorizationTarget target = read_target(input, is_from_glab);
	const portus::Json* const redirect_uri = input.find("redirectUri");
	if (!redirect_uri && !is_from_glab) {
		return url_reply(services.oauth->begin(request.caller, target.role, input.at("returnPath").as_string(),
			request.reply_headers));
	}
	// Only GLab gets the code at an address of its own, and it always names that address.
	if (!is_from_glab || !redirect_uri || !redirect_uri->is_string()) {
		throw meetings::MeetingRefusal(403, "この戻り先からのGoogle認可は許可されていません");
	}
	return url_reply(
		services.oauth->begin_at_glab(request.caller, target, redirect_uri->as_string(), request.operation));
}

portus::Reply post_oauth_completion(const MeetServices& services, MeetRequest& request) {
	if (!request.caller.is_from_glab()) throw meetings::MeetingRefusal(403, "GLabからの依頼を確認できません");
	const portus::Json input = meetings::object_body(request.ctx);
	const AuthorizationTarget target = services.oauth->complete_at_glab(
		request.caller, input.at("state"), input.at("code"), request.operation);
	portus::Json out = portus::Json::object({{"mode", to_text(target.role)}});
	if (target.organization_id) out.set("organizationId", *target.organization_id);
	return http::json_reply(out);
}

portus::Reply get_oauth_callback(const MeetServices& services, MeetRequest& request) {
	const std::string page = services.oauth->complete(request.caller, request.ctx, request.reply_headers);
	return {kFound, "", {{"Location", page}}};
}

}
