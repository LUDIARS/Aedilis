#pragma once
// What POST /api/checkin/gps asks before it receives up to 10 MiB (checkin.md §2.3).
#include <memory>

#include "auth/token_verifier.hpp"
#include "http/admission.hpp"

namespace aedilis::checkin {

inline constexpr const char* kGpsCheckinPath = "/api/checkin/gps";

// Refuses a request to kGpsCheckinPath without a login, and 429 {"error":"rate_limited"} the sixth attempt of a person
// within 60 s. An attempt counts whatever comes of it. tokens must not be null.
[[nodiscard]] http::Admission gps_admission(std::shared_ptr<const auth::TokenVerifier> tokens);

}
