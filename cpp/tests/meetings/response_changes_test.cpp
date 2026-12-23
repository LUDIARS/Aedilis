// What a participant does with their answer (test/meetings.test.ts, test/meeting-participation.test.ts).
#include "meetings/response_changes.hpp"

#include <string>

#include "support/meeting_case.hpp"
#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::booking_access::Visibility;

constexpr const char* kNotOwner = "403 この端末・アカウントには編集権限がありません";
constexpr const char* kOutdated = "409 別の端末で変更されました。再読込してください";

}

AEDILIS_TEST(an_answer_tells_the_organizer_once) {
	MeetingCase one;
	one.add_answer(one.participant);
	CHECK(one.tables.response().owner_id == "participant");
	CHECK(one.tables.rows.notices.size() == 1);
	CHECK(one.tables.rows.notices.front().event == "response_added");
	CHECK(one.tables.rows.notices.front().recipient_id == "host");
	CHECK(refusal_of([&] { one.change_answer(one.participant, 10); }) == kOutdated);
	CHECK(one.tables.rows.notices.size() == 1);
}

AEDILIS_TEST(organizers_are_not_told_about_their_own_answers) {
	MeetingCase one;
	one.add_answer(one.host);
	CHECK(one.tables.rows.notices.empty());
}

AEDILIS_TEST(everybody_answers_once) {
	MeetingCase one;
	one.add_answer(one.participant);
	CHECK(refusal_of([&] { one.add_answer(one.participant); })
		== "409 回答済みです。自分の回答を編集してください");
	one.add_answer(one.stranger);
	CHECK(one.tables.rows.responses.size() == 2);
}

AEDILIS_TEST(an_answer_belongs_to_its_author) {
	MeetingCase one;
	one.add_answer(one.participant);
	CHECK(refusal_of([&] { one.change_answer(one.stranger, 1); }) == kNotOwner);
	CHECK(refusal_of([&] { one.delete_answer(one.stranger, 1); }) == kNotOwner);
	CHECK(refusal_of([&] { one.delete_answer(one.host, 1); }) == kNotOwner);
	one.change_answer(one.participant, 1, answer_body("Renamed"));
	CHECK(one.tables.response().name == "Renamed");
	CHECK(one.tables.response().revision == 2);
}

// Another browser of the same user: the answer belongs to an identity that is not the first one.
AEDILIS_TEST(every_identity_of_the_user_may_delete_the_answer) {
	MeetingCase one;
	one.add_answer(one.participant);
	aedilis::meetings::MeetingActor user = user_actor("other-browser", "cr-participant");
	user.identities.push_back({.id = "participant", .user_id = "cr-participant"});
	CHECK(refusal_of([&] { one.delete_answer(user, 2); }) == kOutdated);
	one.delete_answer(user, 1);
	CHECK(one.tables.rows.responses.empty());
	CHECK(one.tables.rows.notices.back().event == "response_deleted");
}

AEDILIS_TEST(an_answer_is_for_the_version_the_person_saw) {
	MeetingCase one;
	one.change(meeting_body(), 1, one.host);
	CHECK(refusal_of([&] { one.add_answer(one.participant); }) == kOutdated);
	one.add_answer(one.participant, answer_body(), 2);
	CHECK(one.tables.rows.responses.size() == 1);
}

AEDILIS_TEST(answers_end_with_the_final_date_but_can_be_deleted) {
	MeetingCase one;
	one.add_answer(one.participant);
	one.finalize("slot-a", 1, one.host);
	CHECK(refusal_of([&] { one.add_answer(one.stranger, answer_body(), 2); })
		== "409 この会議の回答受付は終了しています");
	one.delete_answer(one.participant, 1);
	CHECK(one.tables.rows.responses.empty());
}

AEDILIS_TEST(guests_need_an_invitation_and_an_identity) {
	MeetingCase closed(meeting_body(), Visibility::Public, false);
	CHECK(refusal_of([&] { closed.add_answer(closed.participant); })
		== "401 この会議に回答するにはCernereへのログインが必要です");
	closed.add_answer(user_actor("member", "cr-member"));
	CHECK(closed.tables.rows.responses.size() == 1);

	MeetingCase open;
	CHECK(refusal_of([&] { open.add_answer({}); }) == "401 Cookieを有効にしてください");
}

AEDILIS_TEST(the_number_of_answers_is_limited) {
	MeetingCase one;
	for (std::size_t i = 0; i < aedilis::meetings::kMaxResponses; ++i) {
		StoredResponse response;
		response.id = "response-" + std::to_string(i);
		response.owner_id = "guest-" + std::to_string(i);
		response.meeting_id = one.id;
		one.tables.rows.responses.push_back(std::move(response));
	}
	CHECK(refusal_of([&] { one.add_answer(one.participant); }) == "409 参加者の上限に達しました");
}

AEDILIS_TEST(answers_of_other_meetings_are_not_found) {
	MeetingCase one;
	one.add_answer(one.participant);
	one.tables.rows.responses.front().meeting_id = "another";
	CHECK(refusal_of([&] { one.delete_answer(one.participant, 1); }) == "404 回答が見つかりません");
}
