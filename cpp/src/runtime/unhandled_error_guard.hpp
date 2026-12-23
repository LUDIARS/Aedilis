#pragma once
// The outermost middleware: an exception a route did not handle becomes 500 "Internal Server Error"
// (runtime.md §2.8). Node logs the whole error with console.error(err); messages and stacks can carry secrets
// or personal data, so only the exception's type and the category of a database error are logged here. Portus
// would log what() for an exception that reached it.
#include <string>

#include "portus/http.hpp"
#include "portus/log.hpp"

namespace aedilis::runtime {

// The log line for an uncaught exception: "[aedilis] unhandled request error: <type>", or for a database error
// "[aedilis] unhandled request error: Database operation failed (<code>[ sqlstate=<sqlstate>])".
// Must be called inside a catch block (it inspects the current exception).
[[nodiscard]] std::string describe_current_exception();

// Middleware that returns internal_error_reply for any exception thrown below it and logs
// describe_current_exception() at error level (standard error and the Vestigium file).
[[nodiscard]] portus::Middleware unhandled_error_guard(portus::Logger log);

}
