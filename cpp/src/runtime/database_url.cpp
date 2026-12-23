#include "runtime/database_url.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <optional>
#include <string>

#include "runtime/startup_error.hpp"

namespace aedilis::runtime {

namespace {

constexpr std::array<std::string_view, 2> kSchemes = {"postgres://", "postgresql://"};
constexpr std::array<std::string_view, 3> kApprovedHosts = {"localhost", "127.0.0.1", "[::1]"};
constexpr std::string_view kApprovedPath = "/aedilis";
constexpr std::string_view kApprovedUser = "aedilis_app";
constexpr unsigned kMaxPort = 65535;

// libpq connection keys that would replace what the URL's authority and path say.
constexpr std::array<std::string_view, 6> kTargetKeys = {"host", "hostaddr", "port", "dbname", "user", "service"};

[[noreturn]] void refuse() {
	throw StartupError(kDatabaseUrlNotApprovedMessage);
}

bool is_printable_ascii(char c) {
	return c > ' ' && c < '\x7f';
}

struct UrlParts {
	std::string_view user;
	std::string_view host;	// IPv6 keeps its brackets
	std::string_view port;	// empty when absent
	std::string_view path;
	std::string_view query;	// without '?'
};

std::string_view without_scheme(std::string_view url) {
	for (const std::string_view scheme : kSchemes) {
		if (url.starts_with(scheme)) return url.substr(scheme.size());
	}
	// Node reports a value that is no URL at all as missing.
	if (!url.contains("://")) throw StartupError(kDatabaseUrlRequiredMessage);
	refuse();
}

// "host[:port]" or "[v6][:port]".
void split_host(std::string_view text, UrlParts& parts) {
	const std::size_t bracket = text.starts_with('[') ? text.find(']') : 0;
	if (bracket == std::string_view::npos) refuse();
	const std::size_t colon = text.find(':', bracket);
	parts.host = text.substr(0, colon);
	if (colon != std::string_view::npos) parts.port = text.substr(colon + 1);
}

UrlParts split_url(std::string_view url) {
	const std::string_view rest = without_scheme(url);
	const std::size_t authority_end = std::min(rest.find_first_of("/?"), rest.size());
	const std::string_view authority = rest.substr(0, authority_end);
	const std::string_view tail = rest.substr(authority_end);

	UrlParts parts;
	const std::size_t at = authority.find('@');
	if (at == std::string_view::npos || authority.find('@', at + 1) != std::string_view::npos) refuse();
	const std::string_view credentials = authority.substr(0, at);
	parts.user = credentials.substr(0, credentials.find(':'));
	split_host(authority.substr(at + 1), parts);

	const std::size_t question = tail.find('?');
	parts.path = tail.substr(0, question);
	if (question != std::string_view::npos) parts.query = tail.substr(question + 1);
	return parts;
}

// decodeURIComponent for ASCII results; nullopt for a malformed escape.
std::optional<std::string> percent_decode(std::string_view text) {
	constexpr std::size_t kHexDigits = 2;
	std::string decoded;
	for (std::size_t at = 0; at < text.size(); ++at) {
		if (text[at] != '%') {
			decoded += text[at];
			continue;
		}
		const std::string_view digits = text.substr(at + 1, kHexDigits);
		unsigned value = 0;
		const char* const end = digits.data() + digits.size();
		const auto parsed = std::from_chars(digits.data(), end, value, 16);
		if (digits.size() != kHexDigits || parsed.ec != std::errc() || parsed.ptr != end) return std::nullopt;
		decoded += static_cast<char>(value);
		at += kHexDigits;
	}
	return decoded;
}

bool is_port(std::string_view text) {
	if (text.empty()) return true;
	unsigned value = 0;
	const char* const end = text.data() + text.size();
	const auto parsed = std::from_chars(text.data(), end, value);
	return parsed.ec == std::errc() && parsed.ptr == end && value <= kMaxPort;
}

// Every key of the query is a plain name outside kTargetKeys.
bool keeps_target(std::string_view query) {
	while (!query.empty()) {
		const std::size_t end = std::min(query.find('&'), query.size());
		const std::string_view key = query.substr(0, std::min(query.find('='), end));
		if (key.contains('%') || std::ranges::contains(kTargetKeys, key)) return false;
		query.remove_prefix(std::min(end + 1, query.size()));
	}
	return true;
}

}

void require_approved_database_url(std::string_view url) {
	if (url.empty()) throw StartupError(kDatabaseUrlRequiredMessage);
	if (!std::ranges::all_of(url, is_printable_ascii) || url.contains('#')) refuse();
	const UrlParts parts = split_url(url);
	if (!std::ranges::contains(kApprovedHosts, parts.host) || !is_port(parts.port) || parts.path != kApprovedPath
		|| percent_decode(parts.user) != kApprovedUser || !keeps_target(parts.query)) {
		refuse();
	}
}

}
