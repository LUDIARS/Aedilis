#include "meetings/notice_policy.hpp"

#include <algorithm>
#include <array>

#include "meetings/discord_client.hpp"
#include "meetings/notice_queue.hpp"
#include "portus/util.hpp"

namespace aedilis::meetings {

namespace {

constexpr std::int64_t kFirstDelayMs = 15'000;
constexpr std::int64_t kMaxDelayMs = 3'600'000;

struct Label {
	MeetingEvent event;
	std::string_view text;
};

constexpr std::array<Label, 6> kLabels = {{
	{MeetingEvent::ResponseAdded, "参加者の回答が届きました"},
	{MeetingEvent::ResponseChanged, "参加者の回答が変更されました"},
	{MeetingEvent::ResponseDeleted, "参加者の回答が削除されました"},
	{MeetingEvent::MeetingChanged, "会議の候補が変更されました。回答を確認してください"},
	{MeetingEvent::MeetingFinalized, "会議の開催日時が確定しました"},
	{MeetingEvent::MeetingCancelled, "会議が中止されました"},
}};

std::string_view label_of(std::string_view event) {
	const auto found =
		std::ranges::find_if(kLabels, [event](const Label& label) { return to_text(label.event) == event; });
	return found == kLabels.end() ? std::string_view("会議が更新されました") : found->text;
}

// 15 s doubled for every failed attempt: 30 s after the first one.
std::int64_t doubled_delay(std::int64_t attempts) {
	std::int64_t delay = kFirstDelayMs;
	for (std::int64_t i = 0; i < attempts && delay < kMaxDelayMs; ++i) delay *= 2;
	return std::min(delay, kMaxDelayMs);
}

// Another attempt would meet the same refusal.
bool is_permanent(int status) {
	return status == 400 || status == 401 || status == 403 || status == 404;
}

}

std::string notice_text(std::string_view event, std::string_view meeting_id, std::string_view public_origin) {
	const std::string id = portus::percent_encode_component(meeting_id);
	std::string text("Aedilis: ");
	text.append(label_of(event)).append("\n");
	return text.append(public_origin).append("/meeting/").append(id).append("?meeting=").append(id);
}

FailedDelivery next_attempt(const std::exception& error, std::int64_t attempts, int max_attempts,
	std::int64_t now_ms) {
	const std::int64_t failed = attempts + 1;
	FailedDelivery next{.attempts = failed, .is_final = failed >= max_attempts,
		.due_at = now_ms + doubled_delay(failed), .error = "identity_or_delivery_unavailable"};
	if (const auto* const refusal = dynamic_cast<const DiscordDeliveryError*>(&error)) {
		next.is_final = next.is_final || is_permanent(refusal->status());
		next.due_at = std::max(next.due_at, now_ms + refusal->retry_after_ms());
		next.error = refusal->what();
	}
	return next;
}

}
