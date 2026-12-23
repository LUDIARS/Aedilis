#pragma once
// Managed Meet as part of the running service.
#include <memory>
#include <string_view>

#include "meet/meet_services.hpp"
#include "persistence/sql_session.hpp"
#include "portus/log.hpp"
#include "runtime/cernere_services.hpp"
#include "runtime/environment.hpp"

namespace aedilis::runtime {

// public_origin is the origin of AEDILIS_PUBLIC_URL. database must not be null; cernere must outlive the result.
// Without the Google client in env the routes answer that it has to be configured.
[[nodiscard]] std::shared_ptr<const meet::MeetServices> managed_meet_services(const Environment& env,
	std::string_view public_origin, std::shared_ptr<persistence::SqlSession> database, CernereServices& cernere,
	portus::Logger log);

}
