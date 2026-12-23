#pragma once
// Sending the queued notices over Discord (startMeetingOutbox in outbox.ts; meetings-session.md §4.5).
#include <atomic>
#include <memory>
#include <string>

#include "cernere/project_requests.hpp"
#include "http/http_call.hpp"
#include "meetings/discord_client.hpp"
#include "meetings/notice_store.hpp"
#include "persistence/sql_session.hpp"
#include "portus/log.hpp"

namespace aedilis::meetings {

struct NoticeDeliverySettings {
	std::string bot_token;	// secret
	std::string public_origin;
	int max_attempts = 0;
};

// A notice is sent at least once: when the service ends between sending and storing the result, it is sent again.
// Thread-safety: deliver_due is called from one thread; stop from any.
class NoticeDelivery {
public:
	// database must not be null.
	NoticeDelivery(NoticeDeliverySettings settings, std::shared_ptr<persistence::SqlSession> database,
		cernere::ProjectRequest ask_cernere, portus::Logger log, http::HttpCall call_discord = &portus::fetch);

	// Send the notices that are due, a few at a time. Failures are stored and logged, never thrown. Blocks.
	void deliver_due();

	// Break off what is being sent and send nothing more. The notice that was being sent is due again later, and the
	// attempt does not count.
	void stop() noexcept { stopped_->store(true); }

private:
	void deliver(const Notice& notice);
	[[nodiscard]] std::string send(const Notice& notice, const std::string& user_id) const;

	const NoticeDeliverySettings settings_;
	const std::shared_ptr<persistence::SqlSession> database_;
	const cernere::ProjectRequest ask_cernere_;
	const portus::Logger log_;
	const std::shared_ptr<std::atomic<bool>> stopped_ = std::make_shared<std::atomic<bool>>(false);
	const DiscordClient discord_;
};

}
