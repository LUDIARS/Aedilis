#pragma once
// {"ok":true}: the reply to a change that has nothing to show.
#include "http/node_reply.hpp"
#include "portus/http.hpp"

namespace aedilis::meetings {

[[nodiscard]] inline portus::Reply ok_reply(int status = 200) {
	return http::json_reply(portus::Json::object({{"ok", true}}), status);
}

}
