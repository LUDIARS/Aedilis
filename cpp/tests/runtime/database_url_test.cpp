// The database target check and the pool policy (runtime.md §3.4, §3.5 steps 2–3, §7.2, §9.2).
#include <chrono>
#include <string>
#include <string_view>

#include "runtime/database_url.hpp"
#include "runtime/runtime_database.hpp"
#include "runtime/startup_error.hpp"
#include "support/test.hpp"

using aedilis::runtime::require_approved_database_url;
using aedilis::runtime::StartupError;

AEDILIS_TEST(approved_database_urls_are_accepted) {
	for (const std::string_view url : {
			"postgres://aedilis_app@localhost/aedilis",
			"postgresql://aedilis_app:secret@127.0.0.1:5432/aedilis",
			"postgresql://aedilis_app:s%40cret@[::1]:5432/aedilis",
			"postgresql://aedilis%5Fapp@[::1]/aedilis",
			"postgresql://aedilis_app:secret@localhost/aedilis?sslmode=disable&connect_timeout=3",
			"postgresql://aedilis_app@localhost/aedilis?",
		}) {
		require_approved_database_url(url);
	}
}

AEDILIS_TEST(values_that_are_no_url_are_reported_as_missing) {
	for (const std::string_view url : {"", "aedilis", "localhost:5432/aedilis"}) {
		CHECK_THROWS_MESSAGE((require_approved_database_url(url), 0), StartupError,
			"AEDILIS_DATABASE_URL is required for the PostgreSQL backend");
	}
}

AEDILIS_TEST(other_targets_are_refused_without_the_url) {
	for (const std::string_view url : {
			"postgresql://other@127.0.0.1/cernere",
			"mysql://aedilis_app@localhost/aedilis",
			"postgresql://aedilis_app@db.example/aedilis",
			"postgresql://aedilis_app@LOCALHOST/aedilis",
			"postgresql://aedilis_app@localhost/aedilis/",
			"postgresql://aedilis_app@localhost/other",
			"postgresql://aedilis_app@localhost",
			"postgresql://localhost/aedilis",
			"postgresql://AEDILIS_APP@localhost/aedilis",
			"postgresql://aedilis%5app@localhost/aedilis",
			"postgresql://aedilis_app@localhost:54x/aedilis",
			"postgresql://aedilis_app@localhost:65536/aedilis",
			"postgresql://aedilis_app@[::1/aedilis",
		}) {
		CHECK_THROWS_MESSAGE((require_approved_database_url(url), 0), StartupError,
			"Ae PostgreSQL connection must use the approved local database and role");
	}
}

// Each of these names localhost to one reader and another target to libpq.
AEDILIS_TEST(urls_libpq_would_read_differently_are_refused) {
	for (const std::string_view url : {
			"postgresql://aedilis_app:x@evil.example@localhost/aedilis",
			"postgresql://aedilis_app@localhost,evil.example/aedilis",
			"postgresql://aedilis_app@localhost:5432,evil.example/aedilis",
			"postgresql://aedilis_app@localhost/aedilis?host=evil.example",
			"postgresql://aedilis_app@localhost/aedilis?sslmode=disable&hostaddr=192.0.2.1",
			"postgresql://aedilis_app@localhost/aedilis?h%6Fst=evil.example",
			"postgresql://aedilis_app@localhost/aedilis?dbname=other",
			"postgresql://aedilis_app@localhost/aedilis?user=postgres",
			"postgresql://aedilis_app@localhost/aedilis#x",
			"postgresql://aedilis_app@local\thost/aedilis",
			"postgresql://aedilis_app:p?x@localhost/aedilis",
		}) {
		CHECK_THROWS_MESSAGE((require_approved_database_url(url), 0), StartupError,
			"Ae PostgreSQL connection must use the approved local database and role");
	}
}

AEDILIS_TEST(the_pool_policy_is_the_one_of_node) {
	const portus::PostgresPolicy policy = aedilis::runtime::service_postgres_policy();
	CHECK(policy.capacity == 4);
	CHECK(policy.acquire_timeout == std::chrono::milliseconds(5000));
	CHECK(policy.connect_timeout == std::chrono::milliseconds(5000));
	CHECK(policy.statement_timeout == std::chrono::milliseconds(10000));
	CHECK(policy.idle_timeout == std::chrono::milliseconds(30000));
	CHECK(policy.application_name == "aedilis");
	// The pool accepts it; nothing connects before the first acquire.
	const portus::PostgresPool pool("postgresql://aedilis_app@localhost/aedilis", policy);
}
