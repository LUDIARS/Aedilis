// What an account is connected for (meet.md §2.2, §7.4, §9.4-6).
#include "meet/authorization_target.hpp"

#include <string>

#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meet;
using aedilis::testing::refusal_of;
using portus::Json;

constexpr const char* kNoRole = "400 認可の種類を選んでください";
constexpr const char* kBadOrganization = "400 組織の指定が不正です";

Json input_of(const char* mode, Json organization_id) {
	return Json::object({{"mode", mode}, {"organizationId", std::move(organization_id)}});
}

std::string refusal_to(const Json& input, bool is_from_glab = true) {
	return refusal_of([&] { return read_target(input, is_from_glab); });
}

}

AEDILIS_TEST(authorization_targets_are_stored_as_text) {
	const AuthorizationTarget creator{GoogleRole::Creator, std::nullopt};
	const AuthorizationTarget organizer{GoogleRole::Organizer, std::nullopt};
	const AuthorizationTarget organization{GoogleRole::Organizer, "org:1"};
	CHECK(encode_target(creator) == "creator");
	CHECK(encode_target(organizer) == "organizer");
	CHECK(encode_target(organization) == "organizer:organization:org:1");
	for (const AuthorizationTarget& target : {creator, organizer, organization}) {
		CHECK(decode_target(encode_target(target)) == target);
	}
	CHECK(decode_target("something else") == creator);
}

AEDILIS_TEST(a_role_must_be_chosen) {
	CHECK(read_target(Json::object({{"mode", "creator"}}), false) == AuthorizationTarget{});
	CHECK(read_target(Json::object({{"mode", "organizer"}}), false).role == GoogleRole::Organizer);
	CHECK(refusal_to(Json::object()) == kNoRole);
	CHECK(refusal_to(Json::object({{"mode", "Creator"}})) == kNoRole);
	CHECK(refusal_to(Json::object({{"mode", Json::array({"creator"})}})) == kNoRole);
}

AEDILIS_TEST(only_a_request_through_glab_names_an_organization) {
	CHECK(read_target(input_of("organizer", "org-1"), true).organization_id == "org-1");
	CHECK(refusal_to(input_of("organizer", "org-1"), false) == kBadOrganization);
	CHECK(refusal_to(input_of("creator", "org-1")) == kBadOrganization);
	for (const Json& id : {Json(), Json(""), Json(1), Json(std::string(201, 'o'))}) {
		CHECK(refusal_to(input_of("organizer", id)) == kBadOrganization);
	}
	CHECK(read_target(input_of("organizer", std::string(200, 'o')), true).organization_id->size() == 200);
}
