#include "runtime/admin_ids.hpp"

#include "lorica/input_budget.hpp"
#include "portus/text.hpp"
#include "runtime/startup_error.hpp"

namespace aedilis::runtime {

AdminIds parse_admin_ids(std::string_view value) {
	lorica::input_budget budget({value.size(), kMaxAdminIds, kMaxAdminIds, 0});
	AdminIds ids;
	std::size_t start = 0;
	for (;;) {
		const std::size_t comma = value.find(',', start);
		const std::size_t length = comma == std::string_view::npos ? std::string_view::npos : comma - start;
		const std::string_view piece = value.substr(start, length);
		if (!budget.consume(piece.size(), 1, 1)) throw StartupError(std::string(kTooManyAdminIdsMessage));
		const std::string_view id = portus::ecma_trim(piece);
		if (!id.empty()) ids.emplace(id);
		if (comma == std::string_view::npos) return ids;
		start = comma + 1;
	}
}

}
