#include "checkin/attestation.hpp"

#include "checkin/signed_token.hpp"

namespace aedilis::checkin {

namespace {

std::optional<CheckinMethod> attested_method(std::string_view text) noexcept {
	const std::optional<CheckinMethod> method = checkin_method_from(text);
	return method == CheckinMethod::Gps ? std::nullopt : method;
}

std::optional<AttestationPurpose> purpose_from(std::string_view text) noexcept {
	if (text == "attendance") return AttestationPurpose::Attendance;
	if (text == "mfa") return AttestationPurpose::Mfa;
	return std::nullopt;
}

// Whether a member is missing, which keeps the default, or is one of the words that parse knows.
template<class Value, class Parse>
bool read_word(const portus::Json& payload, std::string_view key, Parse parse, Value& value) {
	const portus::Json* const member = payload.find(key);
	if (!member) return true;
	const std::optional<Value> known = member->is_string() ? parse(member->as_string()) : std::nullopt;
	if (known) value = *known;
	return known.has_value();
}

std::optional<Attestation> read_attestation(const portus::Json& payload) {
	const portus::Json& user_id = payload.at("sub");
	const portus::Json& facility_id = payload.at("placeId");
	const portus::Json& lan_id = payload.at("lanId");
	const portus::Json& nonce = payload.at("nonce");
	const portus::Json& issued_at = payload.at("issuedAt");
	if (!user_id.is_string() || !facility_id.is_string() || !lan_id.is_string() || !nonce.is_string()
		|| !issued_at.is_number()) {
		return std::nullopt;
	}
	Attestation attestation;
	attestation.user_id = user_id.as_string();
	attestation.facility_id = facility_id.as_string();
	attestation.lan_id = lan_id.as_string();
	attestation.nonce = nonce.as_string();
	attestation.issued_at = issued_at.as_number();
	if (!read_word(payload, "method", &attested_method, attestation.method)
		|| !read_word(payload, "assurance", &assurance_from, attestation.assurance)
		|| !read_word(payload, "purpose", &purpose_from, attestation.purpose)) {
		return std::nullopt;
	}
	return attestation;
}

}

std::optional<Attestation> unverified_attestation(std::string_view token) {
	const std::optional<portus::Json> payload = unverified_payload(token);
	if (!payload) return std::nullopt;
	return read_attestation(*payload);
}

std::optional<Attestation> verified_attestation(std::string_view token, std::string_view public_key_pem) {
	if (!is_signed_with(token, public_key_pem)) return std::nullopt;
	return unverified_attestation(token);
}

}
