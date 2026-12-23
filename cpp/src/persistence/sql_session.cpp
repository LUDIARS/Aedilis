#include "persistence/sql_session.hpp"

namespace aedilis::persistence {

std::optional<Row> SqlSession::get(std::string_view sql, const SqlValues& values) {
	std::vector<Row> rows = all(sql, values);
	if (rows.empty()) return std::nullopt;
	return std::move(rows.front());
}

}
