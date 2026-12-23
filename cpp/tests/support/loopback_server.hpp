#pragma once
// An HttpServer on 127.0.0.1 with a free port, and raw requests to it. Raw sockets keep the path and the
// response headers exactly as sent.
#include <string>
#include <string_view>

#include "portus/event_loop.hpp"
#include "portus/http.hpp"

namespace aedilis::testing {

struct HttpAnswer {
	int status = 0;
	portus::Headers headers;	// lower-case names
	std::string body;
};

class LoopbackServer {
public:
	explicit LoopbackServer(portus::HttpServerOptions options);
	~LoopbackServer();
	LoopbackServer(const LoopbackServer&) = delete;
	LoopbackServer& operator=(const LoopbackServer&) = delete;

	// Send "<method> <target> HTTP/1.1" with Host, Connection: close, extra_headers ("Name: value\r\n" each) and the
	// bytes of body, then read until the server closes. Content-Length is the caller's to add. Throws
	// std::runtime_error when no complete response head arrives.
	[[nodiscard]] HttpAnswer request(std::string_view method, std::string_view target,
		std::string_view extra_headers = {}, std::string_view body = {}) const;

private:
	portus::LoopThread loop_;
	portus::HttpServer server_;
	int port_;
};

}
