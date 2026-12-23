#include "persistence/sql_value.hpp"

#include <cmath>
#include <stdexcept>

#include "portus/json.hpp"

namespace aedilis::persistence {

SqlValue::SqlValue(double number) {
	if (!std::isfinite(number)) throw std::invalid_argument("SQL number must be finite");
	text_ = portus::Json(number).dump();
}

}
