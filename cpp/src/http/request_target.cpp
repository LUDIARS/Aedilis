#include "http/request_target.hpp"

#include <algorithm>
#include <cstddef>

namespace aedilis::http {

namespace {

constexpr std::string_view kEncodedInPath = "\"#<>\\^`{}";
constexpr std::string_view kEncodedInQuery = "\"#<>'";

bool only_kept_characters(std::string_view text, std::string_view encoded) noexcept {
	return std::ranges::all_of(text, [encoded](char c) {
		return c > 0x20 && c < 0x7F && encoded.find(c) == std::string_view::npos;
	});
}

// Remove one "." or "%2e" from the front. False when neither is there.
bool take_dot(std::string_view& segment) noexcept {
	if (segment.starts_with('.')) {
		segment.remove_prefix(1);
		return true;
	}
	if (segment.starts_with("%2e") || segment.starts_with("%2E")) {
		segment.remove_prefix(3);
		return true;
	}
	return false;
}

bool is_dot_segment(std::string_view segment) noexcept {
	if (!take_dot(segment)) return false;
	return segment.empty() || (take_dot(segment) && segment.empty());
}

bool has_dot_segment(std::string_view path) noexcept {
	while (!path.empty()) {
		path.remove_prefix(1);	// the "/" before the segment
		const std::size_t end = std::min(path.find('/'), path.size());
		if (is_dot_segment(path.substr(0, end))) return true;
		path.remove_prefix(end);
	}
	return false;
}

}

bool is_canonical_request_target(std::string_view target) noexcept {
	const std::size_t question = target.find('?');
	const std::string_view path = target.substr(0, question);
	// "//host/…" would be read as another host.
	if (!path.starts_with('/') || path.starts_with("//")) return false;
	if (!only_kept_characters(path, kEncodedInPath) || has_dot_segment(path)) return false;
	if (question == std::string_view::npos) return true;
	const std::string_view query = target.substr(question + 1);
	return !query.empty() && only_kept_characters(query, kEncodedInQuery);
}

}
