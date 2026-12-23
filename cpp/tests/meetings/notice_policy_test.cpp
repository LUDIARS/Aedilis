// What a notice says and when it is sent again (meetings-session.md §7.11, §9.10).
#include "meetings/notice_policy.hpp"

#include <stdexcept>
#include <string>

#include "meetings/discord_client.hpp"
#include "support/test.hpp"

using namespace aedilis::meetings;

AEDILIS_TEST(a_notice_names_the_event_and_the_address) {
	CHECK(notice_text("response_added", "one", "https://ae.example")
		== "Aedilis: 参加者の回答が届きました\nhttps://ae.example/meeting/one?meeting=one");
	CHECK(notice_text("meeting_cancelled", "a/b", "https://ae.example")
		== "Aedilis: 会議が中止されました\nhttps://ae.example/meeting/a%2Fb?meeting=a%2Fb");
	CHECK(notice_text("unknown", "one", "https://ae.example").starts_with("Aedilis: 会議が更新されました\n"));
}

AEDILIS_TEST(attempts_are_made_at_growing_intervals) {
	const std::runtime_error error("private detail");
	const FailedDelivery first = next_attempt(error, 0, 8, 1000);
	CHECK(first.attempts == 1);
	CHECK(!first.is_final);
	CHECK(first.due_at == 1000 + 30'000);
	CHECK(first.error == "identity_or_delivery_unavailable");
	CHECK(next_attempt(error, 3, 8, 0).due_at == 240'000);
	CHECK(next_attempt(error, 7, 8, 0).is_final);
	CHECK(next_attempt(error, 60, 1000, 0).due_at == 3'600'000);
}

AEDILIS_TEST(discord_decides_when_it_refuses) {
	for (const int status : {400, 401, 403, 404}) {
		const FailedDelivery next = next_attempt(DiscordDeliveryError(status, 60'000), 0, 8, 0);
		CHECK(next.is_final);
		CHECK(next.error == "discord_http_" + std::to_string(status));
	}
	const FailedDelivery limited = next_attempt(DiscordDeliveryError(429, 600'000), 0, 8, 0);
	CHECK(!limited.is_final);
	CHECK(limited.due_at == 600'000);
	CHECK(next_attempt(DiscordDeliveryError(429, 1000), 0, 8, 0).due_at == 30'000);
	CHECK(!next_attempt(DiscordDeliveryError(500, 60'000), 0, 8, 0).is_final);
}
