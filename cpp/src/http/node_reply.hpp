#pragma once
// Replies with the Content-Type values Hono sends (runtime.md §10.2-7): c.json() is "application/json" and
// c.text() is "text/plain; charset=UTF-8". Portus' json()/text() use other spellings, so every Aedilis
// route builds its replies here.
#include <string>
#include <string_view>

#include "portus/http.hpp"
#include "portus/json.hpp"

namespace aedilis::http {

inline constexpr const char* kJsonContentType = "application/json";
inline constexpr const char* kTextContentType = "text/plain; charset=UTF-8";

// Body is JSON.stringify(value) (Portus Json::dump), header Content-Type: application/json.
[[nodiscard]] portus::Reply json_reply(const portus::Json& value, int status = 200, portus::HeaderList headers = {});

// {"error":<error>} or {"error":<error>,"code":<code>}, the form of every refusal.
[[nodiscard]] portus::Reply error_reply(int status, std::string_view error, std::string_view code = {});

// Body is the bytes as given, header Content-Type: text/plain; charset=UTF-8.
[[nodiscard]] portus::Reply text_reply(std::string body, int status = 200, portus::HeaderList headers = {});

}
