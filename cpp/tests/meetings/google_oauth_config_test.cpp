// The shared Google OAuth client (auth.md §9.7).
#include "meetings/google_oauth_config.hpp"

#include "support/test.hpp"

using aedilis::meetings::google_oauth_client_config;
using aedilis::runtime::Environment;

AEDILIS_TEST(google_client_is_trimmed) {
	const auto config = google_oauth_client_config(Environment({
		{"AEDILIS_GOOGLE_CLIENT_ID", " shared-client "},
		{"AEDILIS_GOOGLE_CLIENT_SECRET", " server-only-secret "},
	}));
	CHECK(config.client_id == "shared-client");
	CHECK(config.client_secret == "server-only-secret");
}

AEDILIS_TEST(google_client_of_another_service_is_not_used) {
	const auto config = google_oauth_client_config(Environment({
		{"AEDILIS_GOOGLE_CLIENT_ID", ""},
		{"GOOGLE_CLIENT_ID", "other-service-client"},
	}));
	CHECK(config.client_id.empty());
	CHECK(config.client_secret.empty());
}
