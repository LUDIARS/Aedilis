#include "cernere/delegation_digest.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <set>

#include "cernere/composite_error.hpp"
#include "cernere/composite_metadata.hpp"
#include "http/header_text.hpp"
#include "portus/json.hpp"

namespace aedilis::cernere {

namespace {

constexpr std::size_t kMaxAdditionalHeaders = 32;

constexpr std::array<std::string_view, 9> kSemanticHeaders = {
	"accept",
	"accept-language",
	"content-type",
	"content-encoding",
	"content-language",
	"if-match",
	"if-none-match",
	"range",
	"idempotency-key",
};

constexpr std::array<std::string_view, 4> kCredentialHeaders = {
	"authorization",
	"proxy-authorization",
	"cookie",
	"set-cookie",
};

bool carries_credential(std::string_view name) {
	return std::ranges::contains(kCredentialHeaders, name) || name.starts_with("x-cernere-");
}

}

std::string delegation_headers_digest(const portus::Headers& headers, std::span<const std::string_view> additional) {
	if (additional.size() > kMaxAdditionalHeaders) throw CompositeError("Too many delegated semantic headers");
	std::set<std::string_view> names(kSemanticHeaders.begin(), kSemanticHeaders.end());
	names.insert(additional.begin(), additional.end());
	if (std::ranges::any_of(names, &carries_credential)) {
		throw CompositeError("Authentication headers cannot be semantic delegation headers");
	}
	portus::Json entries = portus::Json::array();
	for (const std::string_view name : names) {
		// A header that is present but empty is "", not null.
		const std::optional<std::string> value = headers.combined(name);
		entries.push_back(portus::Json::array(
			{portus::Json(name), value ? portus::Json(http::utf8_from_latin1(*value)) : portus::Json()}));
	}
	return sha256_base64url(entries.dump());
}

}
