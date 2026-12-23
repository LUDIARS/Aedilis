#pragma once
// Managed Meet for GLab (makeGlabManagedMeetTarget; glab.md §2.6). Every step checks again that the caller may go on.
// There is no transaction around it, because it waits for Google: what was done before a step is refused stays done.
#include "glab/delegated_call.hpp"
#include "glab/glab_operation.hpp"
#include "glab/glab_services.hpp"
#include "meet/meet_request.hpp"
#include "portus/http.hpp"

namespace aedilis::glab {

[[nodiscard]] portus::Reply run_managed_meet_operation(const GlabServices& services, meet::MeetHandler handler,
	const GlabOperation& operation, const DelegatedCall& call);

}
