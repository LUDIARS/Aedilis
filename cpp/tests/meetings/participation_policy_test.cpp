// Who may hold a meeting and who may answer (test/meeting-participation.test.ts).
#include "meetings/participation_policy.hpp"

#include "support/meeting_samples.hpp"
#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meetings;
using aedilis::booking_access::Visibility;
using aedilis::testing::guest_actor;
using aedilis::testing::refusal_of;
using aedilis::testing::user_actor;

}

AEDILIS_TEST(only_users_hold_meetings) {
	CHECK(refusal_of([] { require_registered_organizer(guest_actor("guest")); })
		== "401 会議の作成にはCernereへの登録・ログインが必要です");
	CHECK(refusal_of([] { require_registered_organizer(user_actor("member", "cr-member")); }).empty());
}

AEDILIS_TEST(guests_answer_only_where_they_are_accepted) {
	CHECK(refusal_of([] { require_responder(false, guest_actor("guest")); })
		== "401 この会議に回答するにはCernereへのログインが必要です");
	CHECK(refusal_of([] { require_responder(true, guest_actor("guest")); }).empty());
	CHECK(refusal_of([] { require_responder(false, user_actor("member", "cr-member")); }).empty());
}

AEDILIS_TEST(only_public_meetings_accept_guests) {
	CHECK(refusal_of([] { return resolve_guest_setting(true, Visibility::Private); })
		== "400 ログインなしの回答は、公開範囲が「URLを知っている人」の会議だけ受け付けられます");
	CHECK(resolve_guest_setting(true, Visibility::Public));
	CHECK(!resolve_guest_setting(std::nullopt, Visibility::Public));
	CHECK(resolve_guest_setting(std::nullopt, Visibility::Public, true));
	CHECK(!resolve_guest_setting(std::nullopt, Visibility::Internal, true));
	CHECK(!resolve_guest_setting(false, Visibility::Public, true));
}
