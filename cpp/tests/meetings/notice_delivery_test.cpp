// Sending the queued notices (startMeetingOutbox; meetings-session.md §4.5, §9.10).
#include "meetings/notice_delivery.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "portus/util.hpp"
#include "support/meeting_case.hpp"
#include "support/memory_log_sink.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::testing;
using aedilis::booking_access::Visibility;
using portus::Json;

// One notice to the organizer "cernere-host", who has linked Discord.
class DeliveryUnderTest {
public:
	DeliveryUnderTest() {
		MeetingCase one;
		one.add_answer(one.participant);
		tables->rows = one.tables.rows;
		tables->booking.rows = one.tables.booking.rows;
		tables->rows.notices.front().due_at = 0;
		delivery = std::make_unique<aedilis::meetings::NoticeDelivery>(
			aedilis::meetings::NoticeDeliverySettings{"bot-token", "https://ae.example", 8}, tables,
			[](std::string_view, std::string_view, const Json&) {
				return Json::object({{"discord_id", "987654321098765432"}});
			},
			portus::Logger("app", portus::LogLevel::Info, {log}),
			[this](const std::string&, const portus::FetchRequest& request) {
				CHECK(!tables->is_in_transaction());
				sent.push_back(request.body);
				if (during_call) during_call();
				portus::FetchResponse response;
				response.status = status;
				response.body = R"({"id":"1234"})";
				return response;
			});
	}
	DeliveryUnderTest(const DeliveryUnderTest&) = delete;	// the delivery refers to this object
	DeliveryUnderTest& operator=(const DeliveryUnderTest&) = delete;

	[[nodiscard]] const StoredNotice& notice() const { return tables->rows.notices.front(); }

	std::shared_ptr<MeetingTables> tables = std::make_shared<MeetingTables>();
	std::shared_ptr<MemoryLogSink> log = std::make_shared<MemoryLogSink>();
	std::vector<std::string> sent;
	std::function<void()> during_call;
	int status = 200;
	std::unique_ptr<aedilis::meetings::NoticeDelivery> delivery;
};

}

AEDILIS_TEST(a_due_notice_is_sent_once) {
	DeliveryUnderTest test;
	test.delivery->deliver_due();
	CHECK(test.notice().status == "sent");
	CHECK(test.notice().message_id == "1234");
	CHECK(test.sent.size() == 2);
	CHECK(test.sent.back().contains("参加者の回答が届きました"));
	CHECK(!test.sent.back().contains("Review"));	// the title stays on the page
	test.delivery->deliver_due();
	CHECK(test.sent.size() == 2);
}

AEDILIS_TEST(a_notice_that_is_not_wanted_any_more_is_skipped) {
	DeliveryUnderTest off;
	off.tables->rows.identities.front().wants_notices = false;
	off.delivery->deliver_due();
	CHECK(off.notice().status == "skipped");
	CHECK(off.sent.empty());

	// Somebody who answered a meeting that became private must not hear about it.
	DeliveryUnderTest hidden;
	hidden.tables->rows.identities.push_back({.id = "member", .user_id = "cr-member", .wants_notices = true});
	hidden.tables->rows.notices.front().recipient_id = "member";
	hidden.tables->booking.rows.audiences.begin()->second.visibility = Visibility::Private;
	hidden.delivery->deliver_due();
	CHECK(hidden.notice().status == "skipped");
	CHECK(hidden.sent.empty());
}

AEDILIS_TEST(the_organizer_hears_about_a_private_meeting) {
	DeliveryUnderTest test;
	test.tables->booking.rows.audiences.begin()->second.visibility = Visibility::Private;
	test.delivery->deliver_due();
	CHECK(test.notice().status == "sent");
}

AEDILIS_TEST(a_refused_notice_is_stored_as_failed) {
	DeliveryUnderTest test;
	test.status = 403;
	test.delivery->deliver_due();
	CHECK(test.notice().status == "failed");
	CHECK(test.notice().attempts == 1);
	CHECK(test.notice().last_error == "discord_http_403");
	CHECK(test.log->records().size() == 1);
	CHECK(test.log->records().front().msg == "[meetings] notification " + test.notice().id + ": discord_http_403");
}

AEDILIS_TEST(a_notice_waits_for_the_next_attempt) {
	DeliveryUnderTest test;
	test.status = 500;
	const std::int64_t before = portus::now_ms();
	test.delivery->deliver_due();
	CHECK(test.notice().status == "pending");
	CHECK(test.notice().due_at >= before + 30'000);
	test.delivery->deliver_due();
	CHECK(test.sent.size() == 1);
}

AEDILIS_TEST(a_notice_is_kept_from_others_while_it_is_sent) {
	DeliveryUnderTest test;
	test.during_call = [&test] { CHECK(test.notice().due_at >= portus::now_ms() + 100'000); };
	test.delivery->deliver_due();
	CHECK(test.sent.size() == 2);
}

// The notice is due again when its lease ends; the attempt does not count.
AEDILIS_TEST(a_stop_during_the_delivery_counts_no_attempt) {
	DeliveryUnderTest test;
	test.during_call = [&test] {
		test.delivery->stop();
		throw portus::FetchCancelled();
	};
	test.delivery->deliver_due();
	CHECK(test.notice().status == "pending");
	CHECK(test.notice().attempts == 0);
	CHECK(test.log->records().empty());
	test.delivery->deliver_due();
	CHECK(test.sent.size() == 1);
}

AEDILIS_TEST(a_database_failure_is_logged_without_details) {
	DeliveryUnderTest test;
	test.tables->failing_text = "meeting_outbox";
	test.delivery->deliver_due();
	CHECK(test.log->records().size() == 1);
	CHECK(test.log->records().front().msg == "[meetings] outbox failure DatabaseError");
}
