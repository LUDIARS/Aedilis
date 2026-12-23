#include "glab/glab_operation.hpp"

#include <algorithm>
#include <optional>

#include "http/id_form.hpp"

namespace aedilis::glab {

namespace {

// Cut "/segment" off the front of path. nullopt when it does not start with "/".
std::optional<std::string_view> take_segment(std::string_view& path) {
	if (!path.starts_with('/')) return std::nullopt;
	const std::size_t end = std::min(path.find('/', 1), path.size());
	const std::string_view segment = path.substr(1, end - 1);
	path.remove_prefix(end);
	return segment;
}

// /^[1-9][0-9]{0,15}$/
bool is_event_number(std::string_view text) {
	constexpr std::size_t kMaxDigits = 16;
	return !text.empty() && text.size() <= kMaxDigits && text.front() != '0'
		&& std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; });
}

bool is_id(PathId id, std::string_view text) {
	switch (id) {
	case PathId::Facility: return !text.empty();
	case PathId::Reservation:
	case PathId::Meeting: return http::has_id_form(text);
	case PathId::Event: return is_event_number(text);
	case PathId::None: break;
	}
	return false;
}

bool fits(const GlabOperation& operation, std::string_view expected, std::string_view given) {
	if (expected == "{id}") return is_id(operation.id, given);
	if (expected == "{response}") return http::has_id_form(given);
	if (expected == "{kind}") return given == "glab-event";
	return given == expected;
}

}

bool GlabOperation::matches(std::string_view request_method, std::string_view request_path) const {
	if (request_method != method || !request_path.starts_with(kGlabPath)) return false;
	request_path.remove_prefix(kGlabPath.size());
	std::string_view pattern = path;
	while (const std::optional<std::string_view> expected = take_segment(pattern)) {
		const std::optional<std::string_view> given = take_segment(request_path);
		if (!given || !fits(*this, *expected, *given)) return false;
	}
	return request_path.empty();
}

}
