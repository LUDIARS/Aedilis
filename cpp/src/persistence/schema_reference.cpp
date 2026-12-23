#include "persistence/schema_reference.hpp"

#include <cstddef>
#include <iterator>

namespace aedilis::persistence {

namespace {

constexpr std::string_view kText = "text";
constexpr std::string_view kInt8 = "int8";
constexpr std::string_view kFloat8 = "float8";

constexpr SchemaColumn kServiceSchema[] = {
	{"facility_cache", "facility_id", kText},
	{"facility_cache", "display_name", kText},
	{"facility_cache", "source", kText},
	{"facility_cache", "allow_overlap", kInt8},
	{"facility_cache", "raw_json", kText},
	{"facility_cache", "fetched_at", kInt8},

	{"reservation", "id", kText},
	{"reservation", "facility_id", kText},
	{"reservation", "owner_user_id", kText},
	{"reservation", "start_at", kInt8},
	{"reservation", "end_at", kInt8},
	{"reservation", "purpose", kText},
	{"reservation", "state", kText},
	{"reservation", "created_at", kInt8},
	{"reservation", "updated_at", kInt8},

	{"user_display_cache", "user_id", kText},
	{"user_display_cache", "name", kText},
	{"user_display_cache", "updated_at", kInt8},

	{"gateway_registry", "lan_id", kText},
	{"gateway_registry", "public_key_pem", kText},
	{"gateway_registry", "facility_id", kText},
	{"gateway_registry", "label", kText},
	{"gateway_registry", "token_hash", kText},
	{"gateway_registry", "created_at", kInt8},

	{"attendance", "id", kText},
	{"attendance", "user_id", kText},
	{"attendance", "facility_id", kText},
	{"attendance", "lan_id", kText},
	{"attendance", "checked_in_at", kInt8},
	{"attendance", "reservation_id", kText},
	{"attendance", "nonce", kText},
	{"attendance", "method", kText},
	{"attendance", "assurance", kText},
	{"attendance", "created_at", kInt8},

	{"checkin_event_summary", "id", kText},
	{"checkin_event_summary", "lan_id", kText},
	{"checkin_event_summary", "counts_json", kText},
	{"checkin_event_summary", "received_at", kInt8},

	{"gps_checkin_photo", "photo_sha256", kText},
	{"gps_checkin_photo", "user_id", kText},
	{"gps_checkin_photo", "exif_taken_at", kInt8},
	{"gps_checkin_photo", "result", kText},
	{"gps_checkin_photo", "distance_m", kFloat8},
	{"gps_checkin_photo", "attendance_id", kText},
	{"gps_checkin_photo", "created_at", kInt8},

	{"meeting_identity", "id", kText},
	{"meeting_identity", "user_id", kText},
	{"meeting_identity", "notify", kInt8},
	{"meeting_identity", "created_at", kInt8},

	{"meeting_device", "id", kText},
	{"meeting_device", "owner_id", kText},
	{"meeting_device", "salt", kText},
	{"meeting_device", "digest", kText},
	{"meeting_device", "expires_at", kInt8},

	{"meeting_poll", "id", kText},
	{"meeting_poll", "owner_id", kText},
	{"meeting_poll", "title", kText},
	{"meeting_poll", "description", kText},
	{"meeting_poll", "organizer_name", kText},
	{"meeting_poll", "slots_json", kText},
	{"meeting_poll", "venues_json", kText},
	{"meeting_poll", "state", kText},
	{"meeting_poll", "selected_slot", kText},
	{"meeting_poll", "revision", kInt8},
	{"meeting_poll", "created_at", kInt8},
	{"meeting_poll", "updated_at", kInt8},
	{"meeting_poll", "online_allowed", kInt8},
	{"meeting_poll", "guest_responses", kInt8},

	{"meeting_response", "id", kText},
	{"meeting_response", "meeting_id", kText},
	{"meeting_response", "owner_id", kText},
	{"meeting_response", "name", kText},
	{"meeting_response", "comment", kText},
	{"meeting_response", "topic", kText},
	{"meeting_response", "answers_json", kText},
	{"meeting_response", "revision", kInt8},
	{"meeting_response", "default_online", kInt8},
	{"meeting_response", "online_json", kText},

	{"meeting_outbox", "id", kText},
	{"meeting_outbox", "meeting_id", kText},
	{"meeting_outbox", "recipient_id", kText},
	{"meeting_outbox", "event", kText},
	{"meeting_outbox", "status", kText},
	{"meeting_outbox", "attempts", kInt8},
	{"meeting_outbox", "due_at", kInt8},
	{"meeting_outbox", "last_error", kText},
	{"meeting_outbox", "message_id", kText},
	{"meeting_outbox", "created_at", kInt8},

	{"meeting_glab_handoff", "meeting_id", kText},
	{"meeting_glab_handoff", "snapshot_json", kText},

	{"meeting_discord_respondent", "meeting_id", kText},
	{"meeting_discord_respondent", "discord_user_id", kText},
	{"meeting_discord_respondent", "guild_id", kText},
	{"meeting_discord_respondent", "display_name", kText},
	{"meeting_discord_respondent", "owner_id", kText},

	{"meet_organizer", "singleton", kInt8},
	{"meet_organizer", "user_id", kText},

	{"meet_group_organizer", "group_kind", kText},
	{"meet_group_organizer", "group_id", kText},
	{"meet_group_organizer", "user_id", kText},
	{"meet_group_organizer", "updated_at", kInt8},

	{"meet_oauth_state", "state_hash", kText},
	{"meet_oauth_state", "user_id", kText},
	{"meet_oauth_state", "mode", kText},
	{"meet_oauth_state", "verifier", kText},
	{"meet_oauth_state", "expires_at", kInt8},
	{"meet_oauth_state", "return_path", kText},

	{"meet_external_space", "source", kText},
	{"meet_external_space", "resource_id", kText},
	{"meet_external_space", "organizer_id", kText},
	{"meet_external_space", "creator_id", kText},
	{"meet_external_space", "space_name", kText},
	{"meet_external_space", "meeting_uri", kText},
	{"meet_external_space", "status", kText},
	{"meet_external_space", "updated_at", kInt8},

	{"meeting_meet", "meeting_id", kText},
	{"meeting_meet", "organizer_id", kText},
	{"meeting_meet", "creator_id", kText},
	{"meeting_meet", "space_name", kText},
	{"meeting_meet", "meeting_uri", kText},
	{"meeting_meet", "status", kText},
	{"meeting_meet", "updated_at", kInt8},

	{"booking_audience", "resource_type", kText},
	{"booking_audience", "resource_id", kText},
	{"booking_audience", "visibility", kText},
	{"booking_audience", "group_kind", kText},
	{"booking_audience", "group_id", kText},
	{"booking_audience", "group_name", kText},

	{"meeting_facility_reservation", "meeting_id", kText},
	{"meeting_facility_reservation", "reservation_id", kText},
};

consteval std::size_t table_count() {
	std::size_t tables = 0;
	std::string_view previous;
	for (const SchemaColumn& column : kServiceSchema) {
		if (column.table != previous) ++tables;
		previous = column.table;
	}
	return tables;
}

static_assert(std::size(kServiceSchema) == 130);
static_assert(table_count() == 21);

}

std::span<const SchemaColumn> service_schema() noexcept {
	return kServiceSchema;
}

}
