#include "meetings/google_oauth_config.hpp"

#include <string_view>

#include "runtime/environment_names.hpp"

namespace aedilis::meetings {

GoogleOAuthClientConfig google_oauth_client_config(const runtime::Environment& env) {
	const auto trimmed = [&env](std::string_view name) {
		return std::string(env.non_blank(name).value_or(std::string_view()));
	};
	return {.client_id = trimmed(runtime::kEnvGoogleClientId),
		.client_secret = trimmed(runtime::kEnvGoogleClientSecret)};
}

}
