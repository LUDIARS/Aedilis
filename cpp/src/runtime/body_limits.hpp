#pragma once
// Request body limits for every route (decided defaults of the C++ migration).
// The HTTP server reads Content-Length and refuses a larger body before reading it.
#include <cstddef>

namespace aedilis::runtime {

// The largest limit any route may declare (HttpServerOptions::max_route_body_bytes):
// the GPS photo limit plus the default limit.
inline constexpr std::size_t kServerBodyCapBytes = 11599872;
// Routes without their own limit and requests that match no route (HttpServerOptions::max_body_bytes).
inline constexpr std::size_t kDefaultRouteBodyBytes = 1048576;
// POST and PATCH /api/reservations, as on the GLab routes. Node has no limit there; without one, a few bookings
// with a huge purpose would make every list larger than one database result may be.
inline constexpr std::size_t kReservationBodyBytes = 65536;
// The check-in routes that take JSON; over the limit is 413 {"error":"payload_too_large"}. Node has no limit there.
inline constexpr std::size_t kCheckinJsonBodyBytes = 65536;
// POST /api/checkin/gps: MAX_PHOTO_BYTES + 64 KiB; over the limit is 413 {"error":"photo_invalid"}.
inline constexpr std::size_t kGpsPhotoBodyBytes = 10551296;
// /api/meetings*: over the limit is 413 {"error":"入力が大きすぎます"} (stage 6).
inline constexpr std::size_t kMeetingsBodyBytes = 131072;
// /api/meet*: Node's bodyLimit error surfaces as 503 'Meet連携に失敗しました。再読込してください' (stage 7).
inline constexpr std::size_t kManagedMeetBodyBytes = 8192;
// GLab delegation routes (glab.md, stage 8).
inline constexpr std::size_t kGlabDelegationBodyBytes = 65536;

static_assert(kServerBodyCapBytes == kGpsPhotoBodyBytes + kDefaultRouteBodyBytes);
static_assert(kDefaultRouteBodyBytes <= kServerBodyCapBytes);

}
