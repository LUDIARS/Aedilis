#include "meetings/notice_delivery.hpp"

#include <cstdint>
#include <exception>
#include <optional>
#include <utility>

#include "meetings/discord_identity.hpp"
#include "meetings/failure_name.hpp"
#include "meetings/notice_policy.hpp"
#include "portus/util.hpp"

namespace aedilis::meetings {

namespace {

// Longer than one delivery can take.
constexpr std::int64_t kLeaseMs = 120'000;

}

NoticeDelivery::NoticeDelivery(NoticeDeliverySettings settings, std::shared_ptr<persistence::SqlSession> database,
	cernere::ProjectRequest ask_cernere, portus::Logger log, http::HttpCall call_discord)
	: settings_(std::move(settings)),
	  database_(std::move(database)),
	  ask_cernere_(std::move(ask_cernere)),
	  log_(std::move(log)),
	  discord_(settings_.bot_token, std::move(call_discord), stopped_) {}

void NoticeDelivery::deliver_due() {
	if (stopped_->load()) return;
	try {
		for (const Notice& notice : list_due_notices(*database_, portus::now_ms())) {
			if (stopped_->load()) return;
			const std::int64_t now_ms = portus::now_ms();
			if (lease_notice(*database_, notice.id, now_ms, now_ms + kLeaseMs)) deliver(notice);
		}
	} catch (const std::exception& error) {
		// The notices that were not reached are still due.
		log_.error("[meetings] outbox failure " + std::string(failure_name(error)));
	}
}

void NoticeDelivery::deliver(const Notice& notice) {
	try {
		const std::optional<std::string> user_id = notice_receiver(*database_, notice);
		if (!user_id) return mark_skipped(*database_, notice.id);
		mark_sent(*database_, notice.id, send(notice, *user_id));
	} catch (const std::exception& error) {
		if (stopped_->load()) return;
		const FailedDelivery failure =
			next_attempt(error, notice.attempts, settings_.max_attempts, portus::now_ms());
		mark_failed(*database_, notice.id, failure);
		log_.warn("[meetings] notification " + notice.id + ": " + failure.error);
	}
}

std::string NoticeDelivery::send(const Notice& notice, const std::string& user_id) const {
	return discord_.send({
		.recipient_id = linked_discord_id(ask_cernere_, user_id),
		.delivery_id = notice.id,
		.content = notice_text(notice.event, notice.meeting_id, settings_.public_origin),
	});
}

}
