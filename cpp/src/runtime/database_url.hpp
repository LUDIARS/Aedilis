#pragma once
// Which PostgreSQL the service may connect to (server/lib/database-bootstrap.ts, runtime.md §3.5 steps 2–3).
#include <string_view>

namespace aedilis::runtime {

inline constexpr const char* kDatabaseUrlRequiredMessage =
	"AEDILIS_DATABASE_URL is required for the PostgreSQL backend";
inline constexpr const char* kDatabaseUrlNotApprovedMessage =
	"Ae PostgreSQL connection must use the approved local database and role";

// Accept only postgres://aedilis_app[:password]@<host>[:port]/aedilis[?query] with the host localhost, 127.0.0.1
// or [::1], written exactly so; the user name may be percent-encoded. Otherwise throw StartupError with one of the
// messages above, never with a part of the URL (it carries a password). Pure: nothing is contacted.
//
// libpq reads the URL after this check and does not split it exactly as Node's URL does. Everything the two could
// read differently is refused, so the checked target is the one libpq connects to: a second '@', a '#', bytes
// outside printable ASCII, a port that is not a number, and query keys that replace the host, database or user.
void require_approved_database_url(std::string_view url);

}
