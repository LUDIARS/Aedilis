#pragma once
// The meetings for GLab (makeGlabMeetingTarget; glab.md §2.5). The checks of the caller's rights, the handler and the
// checks after it share one transaction. Only an answer of 2xx that is still allowed at its end keeps its changes.
#include "glab/delegated_call.hpp"
#include "glab/glab_operation.hpp"
#include "glab/glab_services.hpp"
#include "portus/http.hpp"

namespace aedilis::glab {

// A GlabOperation::Execute for the paths below "/meetings".
[[nodiscard]] portus::Reply run_meeting_operation(const GlabServices& services, const GlabOperation& operation,
	const DelegatedCall& call);

}
