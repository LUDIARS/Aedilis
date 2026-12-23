#pragma once
// What the check-in handlers work with.
#include <memory>

#include "cernere/project_requests.hpp"
#include "checkin/attendance_notifier.hpp"
#include "checkin/checkin_policy.hpp"
#include "persistence/sql_session.hpp"
#include "portus/log.hpp"
#include "portus/text.hpp"

namespace aedilis::checkin {

// Neither the pointer nor a function may be empty, except local_to_utc, which then refuses times without an offset.
struct CheckinServices {
	std::shared_ptr<persistence::SqlSession> database;
	NotifyAttendance notify;
	cernere::ProjectRequest ask_cernere;	// for the student profiles in the administrators' list
	CheckinPolicy policy;
	portus::LocalTimeToUtc local_to_utc;
	portus::Logger log;
};

}
