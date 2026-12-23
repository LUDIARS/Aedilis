#pragma once
// The check of every request from GLab: it must be for an operation in the table, carry a delegation from Cernere and
// nothing else that identifies somebody, and Cernere must confirm it for exactly these bytes (glabRequestGate in
// request-gate.ts; glab.md §2.2).
#include "glab/glab_operation.hpp"
#include "glab/glab_services.hpp"
#include "http/admission.hpp"
#include "portus/http.hpp"

namespace aedilis::glab {

// Refuses a request below kGlabPath that names no operation (403) or has no usable delegation (401).
[[nodiscard]] http::Admission glab_admission();

// Check the request, also what glab_admission checks, and do the operation. Cernere is asked once and only for a
// request that is complete; a delegation it has confirmed is used up, whatever comes of the operation.
[[nodiscard]] portus::Reply answer_glab_request(const GlabServices& services, const GlabOperation& operation,
	portus::RequestContext& ctx);

}
