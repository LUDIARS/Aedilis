#pragma once
// One operation that GLab may delegate, and which requests are for it (glab.md §2.4–§2.6, §7.1–§7.3).
#include <cstddef>
#include <string_view>

#include "cernere/composite_metadata.hpp"
#include "portus/http.hpp"

namespace aedilis::glab {

struct DelegatedCall;
struct GlabServices;

// The path that all of them have in common.
inline constexpr std::string_view kGlabPath = "/api/integrations/glab";

// Whether the delegation covers the caller's groups as GLab signs them (x-glab-booking-context).
enum class GroupStatement {
	Unused,
	Optional,	// without it the caller has no groups
	Required,
};

// What the variable {id} of the path stands for.
enum class PathId {
	None,
	Facility,		// any text
	Reservation,	// http::has_id_form, also for meetings
	Meeting,
	Event,			// GLab's number of an event
};

struct GlabOperation {
	// Does the work. Throws DelegationEnded; every other failure is a reply.
	using Execute = portus::Reply (*)(const GlabServices& services, const GlabOperation& operation,
		const DelegatedCall& call);

	const char* method;
	const char* path;	// after kGlabPath, as a route
	const char* action;	// its name in Cernere
	cernere::ServiceOperationRisk risk;
	GroupStatement groups;
	PathId id;
	std::size_t max_body_bytes;
	Execute execute;
	bool needs_owner = false;	// only who holds the meeting may do it

	// Whether a request is for this operation. path is the one of the request, not decoded: what is encoded in an
	// unusual way is for no operation.
	[[nodiscard]] bool matches(std::string_view request_method, std::string_view request_path) const;
};

}
