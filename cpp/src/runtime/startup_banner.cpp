#include "runtime/startup_banner.hpp"

#include "runtime/health_body.hpp"
#include "runtime/utf8_path.hpp"

namespace aedilis::runtime {

std::vector<std::string> startup_banner(const ServiceSettings& settings, int bound_port) {
	return {
		"[aedilis] listening on http://localhost:" + std::to_string(bound_port),
		"[aedilis] data dir: " + path_to_utf8(settings.data_dir),
		"[aedilis] database backend: " + std::string(kDatabaseBackend),
		"[aedilis] facilities: " + path_to_utf8(settings.facilities_path),
		"[aedilis] cernere: " + settings.cernere_base_url,
		"[aedilis] audience: " + settings.audience,
		"[aedilis] admin user ids: " + std::to_string(settings.admin_ids.size()),
		"[aedilis] cernere project client: starting (client_id=" + settings.cernere_client_id + ")",
	};
}

}
