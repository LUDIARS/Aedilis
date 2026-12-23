#include "checkin/checkin_handlers.hpp"

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "checkin/attestation_checkin.hpp"
#include "checkin/event_counts.hpp"
#include "checkin/gps_checkin.hpp"
#include "checkin/gps_input.hpp"
#include "http/node_reply.hpp"
#include "http/request_body.hpp"
#include "portus/util.hpp"

namespace aedilis::checkin {

namespace {

portus::Reply refusal_reply(CheckinRefusal refusal) {
	switch (refusal) {
	case CheckinRefusal::AttestationMalformed:
		return http::error_reply(400, "attestation_malformed", "ATTESTATION_MALFORMED");
	case CheckinRefusal::UnknownGateway: return http::error_reply(400, "unknown_gateway", "UNKNOWN_GATEWAY");
	case CheckinRefusal::AttestationInvalid:
		return http::error_reply(400, "attestation_invalid", "ATTESTATION_INVALID");
	case CheckinRefusal::GatewayFacilityMismatch:
		return http::error_reply(403, "gateway_facility_mismatch", "GATEWAY_FACILITY_MISMATCH");
	case CheckinRefusal::GatewayMismatch: return http::error_reply(403, "gateway_mismatch", "GATEWAY_MISMATCH");
	case CheckinRefusal::PurposeMismatch: return http::error_reply(403, "purpose_mismatch", "PURPOSE_MISMATCH");
	case CheckinRefusal::SubjectMismatch: return http::error_reply(403, "subject_mismatch", "SUBJECT_MISMATCH");
	case CheckinRefusal::AssuranceTooLow: return http::error_reply(403, "assurance_too_low", "ASSURANCE_TOO_LOW");
	case CheckinRefusal::AttestationStale: return http::error_reply(400, "attestation_stale", "ATTESTATION_STALE");
	case CheckinRefusal::ReplayDetected: return http::error_reply(409, "replay_detected", "REPLAY_DETECTED");
	}
	std::unreachable();
}

portus::Reply check_in(const CheckinServices& services, const portus::RequestContext& ctx,
	const CheckinSender& sender) {
	const std::optional<portus::Json> body = http::truthy_json_body(ctx);
	const std::string attestation = body ? body->at("attestation").as_string() : std::string();
	if (attestation.empty()) return http::error_reply(400, "bad_request", "ATTESTATION_REQUIRED");
	const CheckinResult result = process_checkin(services, attestation, sender, portus::now_ms());
	if (!result) return refusal_reply(result.error());
	return http::json_reply(portus::Json::object({
		{"ok", true},
		{"attendanceId", result->attendance_id},
		{"matchedReservation", result->reservation_id ? portus::Json(*result->reservation_id) : portus::Json()},
	}));
}

}

auth::AuthenticatedHandler post_attestation(CheckinServices services) {
	return [services = std::move(services)](portus::RequestContext& ctx, const auth::AuthIdentity& caller) {
		return check_in(services, ctx, {.user_id = caller.user_id, .lan_id = {}});
	};
}

auth::AuthenticatedHandler post_gps_checkin(CheckinServices services) {
	return [services = std::move(services)](portus::RequestContext& ctx, const auth::AuthIdentity& caller) {
		const std::expected<GpsInput, GpsRefusal> input =
			read_gps_input(ctx.headers.get("content-type"), ctx.body, services.local_to_utc);
		if (!input) return gps_refusal_reply(input.error());
		const std::expected<CheckedIn, GpsRefusal> result =
			process_gps_checkin(services, *input, caller.user_id, portus::now_ms());
		if (!result) return gps_refusal_reply(result.error());
		return http::json_reply(portus::Json::object({{"ok", true}, {"attendanceId", result->attendance_id}}));
	};
}

GatewayHandler post_gateway_attestation(CheckinServices services) {
	return [services = std::move(services)](portus::RequestContext& ctx, const Gateway& sender) {
		return check_in(services, ctx, {.user_id = {}, .lan_id = sender.lan_id});
	};
}

GatewayHandler post_event_counts(std::shared_ptr<persistence::SqlSession> database) {
	return [database = std::move(database)](portus::RequestContext& ctx, const Gateway& sender) {
		const std::optional<portus::Json> body = http::truthy_json_body(ctx);
		if (!body || !is_event_counts(body->at("counts"))) {
			return http::error_reply(400, "bad_request", "COUNTS_REQUIRED");
		}
		const std::string id = insert_event_counts(*database, sender.lan_id, body->at("counts"), portus::now_ms());
		return http::json_reply(portus::Json::object({{"ok", true}, {"summaryId", id}}));
	};
}

}
