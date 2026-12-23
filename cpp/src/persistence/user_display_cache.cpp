#include "persistence/user_display_cache.hpp"

namespace aedilis::persistence {

void upsert_user_display(SqlSession& session, const std::string& user_id, const std::string& name,
	std::int64_t now_ms) {
	session.run(
		"INSERT INTO user_display_cache(user_id, name, updated_at) VALUES (?, ?, ?) "
		"ON CONFLICT(user_id) DO UPDATE SET name = excluded.name, updated_at = excluded.updated_at",
		{user_id, name, now_ms});
}

std::optional<std::string> find_user_display(SqlSession& session, const std::string& user_id) {
	const std::optional<Row> row = session.get("SELECT name FROM user_display_cache WHERE user_id = ?", {user_id});
	if (!row) return std::nullopt;
	return row->text("name");
}

}
