#include "meet/authorization_target.hpp"

#include <cstddef>

#include "meetings/meeting_refusal.hpp"
#include "portus/text.hpp"

namespace aedilis::meet {

namespace {

constexpr std::string_view kOrganizationPrefix = "organizer:organization:";
constexpr std::size_t kMaxOrganizationIdLength = 200;

GoogleRole read_role(const portus::Json& mode) {
	for (const GoogleRole role : {GoogleRole::Creator, GoogleRole::Organizer}) {
		if (mode.as_string() == to_text(role)) return role;
	}
	throw meetings::MeetingRefusal(400, "認可の種類を選んでください");
}

}

std::string_view to_text(GoogleRole role) noexcept {
	return role == GoogleRole::Organizer ? "organizer" : "creator";
}

std::string encode_target(const AuthorizationTarget& target) {
	if (target.organization_id) return std::string(kOrganizationPrefix) + *target.organization_id;
	return std::string(to_text(target.role));
}

AuthorizationTarget decode_target(std::string_view text) {
	if (text.starts_with(kOrganizationPrefix)) {
		return {GoogleRole::Organizer, std::string(text.substr(kOrganizationPrefix.size()))};
	}
	return {text == to_text(GoogleRole::Organizer) ? GoogleRole::Organizer : GoogleRole::Creator, std::nullopt};
}

AuthorizationTarget read_target(const portus::Json& input, bool is_from_glab) {
	const GoogleRole role = read_role(input.at("mode"));
	const portus::Json* const organization = input.find("organizationId");
	if (!organization) return {role, std::nullopt};
	const std::string& id = organization->as_string();
	if (!is_from_glab || role != GoogleRole::Organizer || id.empty()
		|| portus::utf16_length(id) > kMaxOrganizationIdLength) {
		throw meetings::MeetingRefusal(400, "組織の指定が不正です");
	}
	return {role, id};
}

}
