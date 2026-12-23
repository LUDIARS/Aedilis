#pragma once
// The signed statement of a caller's groups that GLab adds to a request (x-glab-booking-context v1,
// verifyBookingContext; auth.md §7.3). It is bound to the separately authenticated caller and to this exact
// request, and it lives for at most 30 seconds.
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <vector>

#include "booking_access/booking_group.hpp"

namespace aedilis::booking_access {

inline constexpr const char* kBookingContextHeader = "x-glab-booking-context";
inline constexpr std::size_t kMinContextSecretBytes = 32;

// Every reason to refuse an assertion. The message says nothing more: the caller must not learn which check failed.
class InvalidBookingContext : public std::runtime_error {
public:
	InvalidBookingContext() : std::runtime_error("Invalid booking context") {}
};

// What the assertion must have been signed for.
struct SignedRequest {
	std::string_view user_id;	// the authenticated caller; empty refuses the assertion
	std::string_view method;	// as received, so HEAD stays HEAD
	std::string_view target;	// path and query
	std::string_view body;		// after Node's UTF-8 decoding; empty for GET and HEAD
};

// The groups in a valid assertion "<base64url payload>.<base64url HMAC-SHA256>". secret is the UTF-8 bytes of
// GLAB_AEDILIS_CONTEXT_SECRET, untrimmed; a shorter one than kMinContextSecretBytes refuses every assertion.
// Throws InvalidBookingContext.
[[nodiscard]] std::vector<BookingGroup> verify_booking_context(std::string_view assertion, std::string_view secret,
	const SignedRequest& request, std::int64_t now_ms);

}
