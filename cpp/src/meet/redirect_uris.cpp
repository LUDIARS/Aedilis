#include "meet/redirect_uris.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>

#include "http/request_target.hpp"
#include "meetings/meeting_refusal.hpp"
#include "portus/text.hpp"
#include "portus/url.hpp"
#include "portus/util.hpp"
#include "runtime/service_origin.hpp"

namespace aedilis::meet {

namespace {

struct RedirectUri {
	std::string href;
	bool is_acceptable = false;	// it may be in the list, and href is the one way to write it
};

// text without what URL leaves out: control characters and spaces at both ends, and tabs and line breaks anywhere.
std::string without_url_spaces(std::string_view text) {
	const auto is_edge = [](char c) { return static_cast<unsigned char>(c) <= 0x20; };
	while (!text.empty() && is_edge(text.front())) text.remove_prefix(1);
	while (!text.empty() && is_edge(text.back())) text.remove_suffix(1);
	std::string out(text);
	std::erase_if(out, [](char c) { return c == '\t' || c == '\n' || c == '\r'; });
	return out;
}

bool is_plain_host(std::string_view host) {
	return std::ranges::all_of(host, [](char c) {
		return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == ':';
	});
}

std::optional<RedirectUri> read_redirect_uri(std::string_view text) {
	const std::string address = without_url_spaces(text);
	portus::Url url;
	if (!portus::parse_url(address, url)) return std::nullopt;
	const bool is_protected = url.scheme == "https" || (url.scheme == "http" && runtime::is_loopback(url));
	// parse_url drops a fragment and reads "\" as a part of the host.
	const bool is_only_a_path = address.find_first_of("@?#\\") == std::string::npos && is_plain_host(url.host)
		&& http::is_canonical_request_target(url.target);
	return RedirectUri{url.origin() + url.target, is_protected && is_only_a_path};
}

}

std::vector<std::string> parse_redirect_uris(std::string_view list) {
	std::vector<std::string> uris;
	for (const std::string& item : portus::split(list, ',')) {
		std::optional<RedirectUri> uri = read_redirect_uri(portus::ecma_trim(item));
		if (!uri || !uri->is_acceptable || std::ranges::find(uris, uri->href) != uris.end()) continue;
		uris.push_back(std::move(uri->href));
	}
	return uris;
}

std::string require_redirect_uri(const std::vector<std::string>& allowed, std::string_view uri) {
	const std::optional<RedirectUri> given = read_redirect_uri(uri);
	if (!given) throw meetings::MeetingRefusal(400, "戻り先が不正です");
	if (!given->is_acceptable || std::ranges::find(allowed, given->href) == allowed.end()) {
		throw meetings::MeetingRefusal(403, "この戻り先からのGoogle認可は許可されていません");
	}
	return given->href;
}

}
