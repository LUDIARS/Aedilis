#include "runtime/unhandled_error_guard.hpp"

#include <exception>
#include <typeinfo>
#include <utility>

#include "persistence/db_error.hpp"
#include "runtime/fallback_replies.hpp"

namespace aedilis::runtime {

namespace {

constexpr std::string_view kPrefix = "[aedilis] unhandled request error: ";

}

std::string describe_current_exception() {
	std::string line(kPrefix);
	try {
		throw;
	} catch (const persistence::DatabaseError& error) {
		line += persistence::describe(error);
	} catch (const std::exception& error) {
		line += typeid(error).name();
	} catch (...) {
		line += "unknown exception";
	}
	return line;
}

portus::Middleware unhandled_error_guard(portus::Logger log) {
	return [log = std::move(log)](portus::RequestContext& ctx, const portus::Next& next) -> portus::Reply {
		try {
			return next();
		} catch (...) {
			// A logging failure must not turn into a second exception on the request path.
			try {
				log.error(describe_current_exception());
			} catch (...) {
			}
		}
		portus::RequestHead head;
		head.method = ctx.method;
		head.target = ctx.target;
		return internal_error_reply(head);
	};
}

}
