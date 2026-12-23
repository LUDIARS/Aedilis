#pragma once
// The meetings as part of the running service: what their handlers share, and the delivery of their notices.
#include <filesystem>
#include <memory>
#include <optional>

#include "facility/facility.hpp"
#include "meetings/meeting_services.hpp"
#include "meetings/notice_delivery.hpp"
#include "persistence/sql_session.hpp"
#include "portus/log.hpp"
#include "runtime/cernere_services.hpp"
#include "runtime/environment.hpp"
#include "runtime/periodic_worker.hpp"

namespace aedilis::runtime {

class MeetingRuntime {
public:
	// Reads the settings of the meetings from env and from the checkout at cwd. database and facilities must not be
	// null; cernere must outlive this object. Throws StartupError.
	MeetingRuntime(const Environment& env, const std::filesystem::path& cwd,
		std::shared_ptr<persistence::SqlSession> database,
		std::shared_ptr<const facility::FacilitySource> facilities, CernereServices& cernere, portus::Logger log);
	~MeetingRuntime();	// stop()
	MeetingRuntime(const MeetingRuntime&) = delete;
	MeetingRuntime& operator=(const MeetingRuntime&) = delete;

	// Begin to send notices, when the Discord bot is configured.
	void start();

	// Break off the delivery of notices without waiting for it. It may be waiting for Cernere, so stop the
	// connections there next.
	void request_stop() noexcept;

	// Wait for the end of the delivery and forget every login. Call it after the HTTP server has stopped and before
	// the database is closed.
	void stop();

	[[nodiscard]] const std::shared_ptr<const meetings::MeetingServices>& services() const noexcept {
		return services_;
	}

private:
	std::shared_ptr<const meetings::MeetingServices> services_;
	std::optional<meetings::NoticeDelivery> notices_;	// only when the Discord bot is configured
	std::optional<PeriodicWorker> notice_worker_;		// last: it uses notices_
};

}
