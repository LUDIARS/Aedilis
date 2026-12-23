#include "glab/glab_routes.hpp"

#include <string>

#include "glab/glab_replies.hpp"
#include "glab/operation_table.hpp"
#include "glab/request_gate.hpp"

namespace aedilis::glab {

namespace {

portus::Reply too_large_reply(const portus::RequestHead&) {
	return ended_reply(413);
}

}

std::vector<portus::RouteDef> glab_routes(const std::shared_ptr<const GlabServices>& services) {
	std::vector<portus::RouteDef> routes;
	for (const GlabOperation& operation : glab_operations()) {
		portus::RouteDef& row = routes.emplace_back(operation.method, std::string(kGlabPath) + operation.path,
			[services, &operation](portus::RequestContext& ctx) {
				return answer_glab_request(*services, operation, ctx);
			});
		row.with_body_limit(operation.max_body_bytes, &too_large_reply).without_body_merge();
	}
	return routes;
}

}
