#include "runtime/database_probe.hpp"

namespace aedilis::runtime {

bool database_reachable(persistence::SqlSession& database) noexcept {
	try {
		static_cast<void>(database.all(kHealthSql));
		return true;
	} catch (...) {
		// Any database failure means "not healthy"; the reason is deliberately not reported (runtime.md §2.4).
		return false;
	}
}

}
