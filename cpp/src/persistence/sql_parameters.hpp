#pragma once
// postgresParameters of server/persistence/sql-parameters.ts (runtime.md §7.3).
#include <string>
#include <string_view>

namespace aedilis::persistence {

// Replace each `?` placeholder with $1, $2, … . Quoted text ('…', "…" with doubled quotes), `--` comments and
// `/* */` comments are copied unchanged. Throws std::invalid_argument "Invalid SQL literal" or
// "Invalid SQL comment" for one that is not closed.
// Not recognised, because no statement of the service has them: $$ quotes, E'' escapes, the jsonb ? operator.
[[nodiscard]] std::string postgres_parameters(std::string_view sql);

}
