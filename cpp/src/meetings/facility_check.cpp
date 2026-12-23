#include "meetings/facility_check.hpp"

#include <optional>

#include "facility/facility_cache.hpp"
#include "meetings/meeting_refusal.hpp"

namespace aedilis::meetings {

portus::Json public_facilities(const facility::FacilitySource& source) {
	portus::Json out = portus::Json::array();
	for (const facility::Facility& facility : source.list()) {
		out.push_back(portus::Json::object({{"id", facility.id}, {"name", facility.name}}));
	}
	return out;
}

void check_facilities(persistence::SqlSession& session, const facility::FacilitySource& source,
	const std::vector<MeetingVenue>& venues, std::int64_t now_ms) {
	for (const MeetingVenue& venue : venues) {
		if (!venue.facility_id) continue;
		const std::optional<facility::Facility> facility = source.find(*venue.facility_id);
		if (!facility || facility->name != venue.name) {
			throw MeetingRefusal(400, "施設が変更されています。施設一覧を再読込して選び直してください");
		}
		facility::sync_facility_cache(session, source.source_name(), *facility, now_ms);
	}
}

}
