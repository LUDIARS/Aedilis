#pragma once
// application/x-www-form-urlencoded text as URLSearchParams writes it (meet.md §7.3).
#include <initializer_list>
#include <string>
#include <string_view>

namespace aedilis::http {

struct FormField {
	std::string_view name;
	std::string_view value;	// UTF-8
};

// "name=value" pairs joined with "&", in the given order. A space becomes "+". portus::percent_encode_component keeps
// other characters and cannot stand in for this.
[[nodiscard]] std::string form_text(std::initializer_list<FormField> fields);

}
