#pragma once
// An attendance record and the words it uses (CONTRACTS §4).
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace aedilis::checkin {

// How the person was recognised.
enum class CheckinMethod {
	Face,
	FacePassive,
	Passkey,
	StaffOverride,
	Session,
	Password,
	Gps,	// recorded only by the GPS check-in, never claimed by an attestation
};

// How much the recognition is worth, the least first: the order decides whether a minimum is met.
enum class Assurance { Low, Medium, High, Manual };

// "face", "face_passive", …, "low", …, as stored, sent and signed.
[[nodiscard]] std::string_view to_text(CheckinMethod method) noexcept;
[[nodiscard]] std::string_view to_text(Assurance assurance) noexcept;
[[nodiscard]] std::optional<CheckinMethod> checkin_method_from(std::string_view text) noexcept;
[[nodiscard]] std::optional<Assurance> assurance_from(std::string_view text) noexcept;

struct NewAttendance {
	std::string user_id;	// Cernere's sub
	std::string facility_id;
	std::string lan_id;		// the gateway
	std::int64_t checked_in_at = 0;
	std::optional<std::string> reservation_id;	// none for a walk-in
	std::string nonce;		// unique among all records: the same evidence counts once
	CheckinMethod method = CheckinMethod::Passkey;
	Assurance assurance = Assurance::Medium;
};

// A check-in that was recorded.
struct CheckedIn {
	std::string attendance_id;
	std::optional<std::string> reservation_id;

	[[nodiscard]] bool operator==(const CheckedIn&) const = default;
};

}
