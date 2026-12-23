#include "meetings/actor_resolution.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

#include "cernere/authority_http.hpp"
#include "meetings/device_store.hpp"
#include "meetings/discord_respondent_store.hpp"
#include "meetings/identity_store.hpp"
#include "meetings/meeting_cookies.hpp"
#include "meetings/meeting_refusal.hpp"
#include "portus/util.hpp"

namespace aedilis::meetings {

namespace {

using booking_access::BookingPrincipal;

// /^[0-9a-f-]{36}$/i
bool is_meeting_id(std::string_view text) {
	constexpr std::size_t kLength = 36;
	return text.size() == kLength && std::ranges::all_of(text, [](char c) {
		return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F') || c == '-';
	});
}

// Somebody who answers this one meeting as a member of the Discord server.
std::optional<MeetingActor> discord_respondent(persistence::SqlSession& session, const portus::RequestContext& ctx,
	std::int64_t now_ms) {
	const std::string& meeting_id = ctx.params.at("id").as_string();
	if (!is_meeting_id(meeting_id)) return std::nullopt;
	std::optional<MeetingIdentity> identity =
		find_device_identity(session, read_cookie(ctx.headers, kDiscordCookie), meeting_id, now_ms);
	if (!identity || identity->user_id) return std::nullopt;
	std::optional<std::string> name = find_discord_name(session, meeting_id, identity->id);
	if (!name) return std::nullopt;
	MeetingActor actor;
	actor.identities.push_back(std::move(*identity));
	actor.discord_name = std::move(name);
	return actor;
}

// The user a meeting may be held by: one who signed in to Aedilis, or one whom GLab vouches for.
std::optional<std::string> meeting_user(const std::optional<auth::AuthIdentity>& caller,
	const BookingPrincipal& principal) {
	if (caller && caller->project_key == cernere::kProjectKey) return caller->user_id;
	if (principal.is_from_glab) return principal.user_id;
	return std::nullopt;
}

}

MeetingActor registered_actor(persistence::SqlSession& session, BookingPrincipal principal) {
	MeetingActor actor;
	if (principal.user_id) actor.identities = list_identities_of(session, *principal.user_id);
	actor.principal = std::move(principal);
	return actor;
}

MeetingActor resolve_actor(persistence::SqlSession& session, const portus::RequestContext& ctx,
	const booking_access::RouteIdentities& identities, const auth::TokenVerifier& tokens,
	std::string_view context_secret) {
	const std::int64_t now_ms = portus::now_ms();
	if (!identities.meeting) {
		if (std::optional<MeetingActor> guest = discord_respondent(session, ctx, now_ms)) return std::move(*guest);
	}
	const std::optional<auth::AuthIdentity> caller = booking_access::booking_identity(ctx, tokens, identities);
	BookingPrincipal principal = booking_access::booking_principal(ctx, caller, context_secret, now_ms);
	principal.user_id = meeting_user(caller, principal);
	MeetingActor actor = registered_actor(session, std::move(principal));
	std::optional<MeetingIdentity> device =
		find_device_identity(session, read_cookie(ctx.headers, kDeviceCookie), std::nullopt, now_ms);
	// A linked identity counts only with its user's login.
	if (device && !device->user_id && !actor.owns(device->id)) actor.identities.push_back(std::move(*device));
	return actor;
}

void ensure_identity(persistence::SqlSession& session, MeetingActor& actor, bool is_https,
	portus::HeaderList& reply_headers, std::int64_t now_ms) {
	if (actor.current()) return;
	MeetingIdentity identity = insert_identity(session, actor.user_id(), now_ms);
	if (!actor.user_id()) {
		const std::string device = add_device(session, identity.id, std::chrono::seconds(kDeviceSeconds), now_ms);
		reply_headers.push_back(device_cookie(device, is_https));
	}
	actor.identities.push_back(std::move(identity));
}

void link_browser(persistence::SqlSession& session, const portus::Headers& headers, const MeetingActor& actor,
	bool is_https, portus::HeaderList& reply_headers, std::int64_t now_ms) {
	if (!actor.user_id()) throw MeetingRefusal(401, "Cernereへのログインが必要です");
	const std::optional<MeetingIdentity> device =
		find_device_identity(session, read_cookie(headers, kDeviceCookie), std::nullopt, now_ms);
	if (device) {
		if (device->user_id && device->user_id != actor.user_id()) {
			throw MeetingRefusal(409, "別のアカウントに登録済みです");
		}
		link_identity(session, device->id, *actor.user_id());
		remove_devices_of(session, device->id);
	}
	reply_headers.push_back(expired_device_cookie(is_https));
}

}
