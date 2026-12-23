#pragma once
// The request to Google's token endpoint, which both redeems codes and refreshes tokens (meet.md §4.2 G1, G3).
#include <string>
#include <utility>

#include "portus/net.hpp"

namespace aedilis::meet {

inline constexpr const char* kGoogleTokenUrl = "https://oauth2.googleapis.com/token";

// form holds the client secret: do not write the request to a log.
[[nodiscard]] inline portus::FetchRequest token_request(std::string form) {
	portus::FetchRequest request;
	request.method = "POST";
	request.headers = {{"content-type", "application/x-www-form-urlencoded;charset=UTF-8"}};
	request.body = std::move(form);
	return request;
}

}
