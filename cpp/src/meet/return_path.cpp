#include "meet/return_path.hpp"

#include "http/id_form.hpp"

namespace aedilis::meet {

namespace {

constexpr std::string_view kMeetingPage = "/meeting/";
constexpr std::string_view kExternalPrefix = "external:";
constexpr std::string_view kGlabPrefix = "external:glab:";

static_assert(kGlabPrefix.starts_with(kExternalPrefix));

}

std::string page_return_path(std::string_view asked) {
	if (asked.starts_with(kMeetingPage) && http::has_id_form(asked.substr(kMeetingPage.size()))) {
		return std::string(asked);
	}
	return "/meetings";
}

std::string glab_return_path(std::string_view redirect_uri) {
	return std::string(kGlabPrefix).append(redirect_uri);
}

std::optional<std::string> glab_redirect_uri(std::string_view return_path) {
	if (!return_path.starts_with(kGlabPrefix)) return std::nullopt;
	return std::string(return_path.substr(kGlabPrefix.size()));
}

bool is_external_return(std::string_view return_path) noexcept {
	return return_path.starts_with(kExternalPrefix);
}

}
