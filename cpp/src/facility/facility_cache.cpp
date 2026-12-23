#include "facility/facility_cache.hpp"

#include "facility/facility_json.hpp"

namespace aedilis::facility {

namespace {

int flag(bool value) {
	return value ? 1 : 0;
}

}

std::optional<CachedFacility> find_cached_facility(persistence::SqlSession& session, std::string_view id) {
	const std::optional<persistence::Row> row =
		session.get("SELECT display_name, allow_overlap FROM facility_cache WHERE facility_id = ?", {id});
	if (!row) return std::nullopt;
	return CachedFacility{row->text("display_name"), row->integer("allow_overlap") != 0};
}

bool sync_facility_cache(persistence::SqlSession& session, std::string_view source_name, const Facility& facility,
	std::int64_t now_ms) {
	session.run(
		"INSERT INTO facility_cache (facility_id, display_name, source, allow_overlap, raw_json, fetched_at) "
		"VALUES (?, ?, ?, ?, ?, ?) ON CONFLICT(facility_id) DO UPDATE SET display_name = excluded.display_name, "
		"source = excluded.source, raw_json = excluded.raw_json, fetched_at = excluded.fetched_at",
		{facility.id, facility.name, source_name, flag(facility.allows_overlap),
			facility_json(facility, facility.allows_overlap).dump(), now_ms});
	const std::optional<CachedFacility> cached = find_cached_facility(session, facility.id);
	return cached && cached->allows_overlap;
}

void set_facility_overlap(persistence::SqlSession& session, std::string_view id, bool allows_overlap) {
	session.run("UPDATE facility_cache SET allow_overlap = ? WHERE facility_id = ?", {flag(allows_overlap), id});
}

}
