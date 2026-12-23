#include "http/node_reply.hpp"

#include <utility>

namespace aedilis::http {

namespace {

portus::HeaderList with_content_type(const char* type, portus::HeaderList headers) {
	portus::HeaderList out;
	out.reserve(headers.size() + 1);
	out.emplace_back("Content-Type", type);
	for (auto& header : headers) out.push_back(std::move(header));
	return out;
}

}

portus::Reply json_reply(const portus::Json& value, int status, portus::HeaderList headers) {
	return portus::Reply(status, value.dump(), with_content_type(kJsonContentType, std::move(headers)));
}

portus::Reply error_reply(int status, std::string_view error, std::string_view code) {
	portus::Json body = portus::Json::object({{"error", error}});
	if (!code.empty()) body.set("code", code);
	return json_reply(body, status);
}

portus::Reply text_reply(std::string body, int status, portus::HeaderList headers) {
	return portus::Reply(status, std::move(body), with_content_type(kTextContentType, std::move(headers)));
}

}
