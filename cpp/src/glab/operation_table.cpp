#include "glab/operation_table.hpp"

#include <algorithm>
#include <array>

#include "facility/facility_routes.hpp"
#include "glab/managed_meet_target.hpp"
#include "glab/meeting_target.hpp"
#include "glab/reservation_target.hpp"
#include "meet/oauth_handlers.hpp"
#include "meet/space_handlers.hpp"
#include "reservation/reservation_reads.hpp"
#include "reservation/reservation_writes.hpp"
#include "runtime/body_limits.hpp"

namespace aedilis::glab {

namespace {

using enum cernere::ServiceOperationRisk;

constexpr auto kUnused = GroupStatement::Unused;
constexpr auto kOptional = GroupStatement::Optional;
constexpr auto kRequired = GroupStatement::Required;

constexpr std::size_t kNoBody = 0;
constexpr std::size_t kBody = runtime::kGlabDelegationBodyBytes;
constexpr std::size_t kMeetBody = runtime::kManagedMeetBodyBytes;

constexpr bool kOwnerOnly = true;

template<MakeFacilityHandler kMakeHandler>
portus::Reply facility(const GlabServices& services, const GlabOperation&, const DelegatedCall& call) {
	return run_facility_operation(services, kMakeHandler, call);
}

template<MakeReservationHandler kMakeHandler>
portus::Reply reservation(const GlabServices& services, const GlabOperation&, const DelegatedCall& call) {
	return run_reservation_operation(services, kMakeHandler, call);
}

template<meet::MeetHandler kHandler>
portus::Reply managed_meet(const GlabServices& services, const GlabOperation& operation, const DelegatedCall& call) {
	return run_managed_meet_operation(services, kHandler, operation, call);
}

auth::AuthenticatedHandler get_capabilities(reservation::ReservationServices) {
	return &reservation::reservation_capabilities;
}

using enum PathId;

constexpr std::array<GlabOperation, 25> kOperations = {{
	{"GET", "/facilities", "facility.list", Read, kUnused, None, kNoBody, &facility<&facility::list_facilities>},
	{"GET", "/facilities/{id}", "facility.read", Read, kUnused, Facility, kNoBody, &facility<&facility::get_facility>},
	{"GET", "/reservations/capabilities", "reservation.capabilities", Read, kUnused, None, kNoBody,
		&reservation<&get_capabilities>},
	{"GET", "/reservations", "reservations.list", SensitiveRead, kOptional, None, kNoBody,
		&reservation<&reservation::list_visible_reservations>},
	{"GET", "/reservations/mine", "reservations.own", SensitiveRead, kOptional, None, kNoBody,
		&reservation<&reservation::list_own_reservations>},
	{"POST", "/reservations", "reservations.create", Important, kOptional, None, kBody,
		&reservation<&reservation::post_reservation>},
	{"PATCH", "/reservations/{id}", "reservations.update", Important, kOptional, Reservation, kBody,
		&reservation<&reservation::patch_reservation>},
	{"DELETE", "/reservations/{id}", "reservations.delete", Important, kOptional, Reservation, kNoBody,
		&reservation<&reservation::delete_reservation>},

	{"GET", "/meetings", "meetings.list.read", SensitiveRead, kRequired, None, kNoBody, &run_meeting_operation},
	{"GET", "/meetings/mine", "meetings.mine.read", SensitiveRead, kRequired, None, kNoBody, &run_meeting_operation},
	{"POST", "/meetings", "meetings.create", Important, kRequired, None, kBody, &run_meeting_operation},
	{"GET", "/meetings/{id}", "meetings.read", SensitiveRead, kRequired, Meeting, kNoBody, &run_meeting_operation},
	{"PATCH", "/meetings/{id}", "meetings.update", Important, kRequired, Meeting, kBody, &run_meeting_operation,
		kOwnerOnly},
	{"DELETE", "/meetings/{id}", "meetings.cancel", Important, kRequired, Meeting, kBody, &run_meeting_operation,
		kOwnerOnly},
	{"POST", "/meetings/{id}/finalize", "meetings.finalize", Important, kRequired, Meeting, kBody,
		&run_meeting_operation, kOwnerOnly},
	{"POST", "/meetings/{id}/responses", "meetings.response.create", Important, kRequired, Meeting, kBody,
		&run_meeting_operation},
	{"PATCH", "/meetings/{id}/responses/{response}", "meetings.response.update", Important, kRequired, Meeting, kBody,
		&run_meeting_operation},
	{"POST", "/meetings/{id}/glab-event/finalize", "meetings.glab-event.finalize", Important, kRequired, Meeting, kBody,
		&run_meeting_operation, kOwnerOnly},
	{"POST", "/meetings/{id}/glab-event/cancel", "meetings.glab-event.cancel", Important, kRequired, Meeting, kBody,
		&run_meeting_operation, kOwnerOnly},

	{"GET", "/meet/status", "meet.status.read", SensitiveRead, kRequired, None, kNoBody,
		&managed_meet<&meet::get_status>},
	{"POST", "/meet/oauth/start", "meet.oauth.start", Important, kRequired, None, kMeetBody,
		&managed_meet<&meet::post_oauth_start>},
	{"POST", "/meet/oauth/complete", "meet.oauth.complete", Important, kRequired, None, kMeetBody,
		&managed_meet<&meet::post_oauth_completion>},
	{"POST", "/meet/external/{kind}/{id}", "meet.external.create", Important, kRequired, Event, kMeetBody,
		&managed_meet<&meet::post_event_space>},
	{"GET", "/meet/{id}", "meet.read", SensitiveRead, kRequired, Meeting, kNoBody,
		&managed_meet<&meet::get_meeting_space>},
	{"POST", "/meet/{id}", "meet.create", Important, kRequired, Meeting, kMeetBody,
		&managed_meet<&meet::post_meeting_space>, kOwnerOnly},
}};

}

std::span<const GlabOperation> glab_operations() noexcept {
	return kOperations;
}

const GlabOperation* find_operation(std::string_view method, std::string_view path) {
	const auto found = std::ranges::find_if(kOperations,
		[&](const GlabOperation& operation) { return operation.matches(method, path); });
	return found == kOperations.end() ? nullptr : &*found;
}

}
