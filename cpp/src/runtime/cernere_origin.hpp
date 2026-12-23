#pragma once
// The part of CERNERE_BASE_URL that every Cernere client uses (auth.md §4.4, §10.4-14).
#include <string>
#include <string_view>

namespace aedilis::runtime {

inline constexpr const char* kInvalidCernereOriginMessage =
	"Cernere authority must be an HTTPS or loopback HTTP origin";
inline constexpr const char* kUnsupportedCernereHttpsMessage =
	"[aedilis] CERNERE_BASE_URL must be a loopback http:// origin: the project WebSocket client has no TLS";

// The origin without a trailing slash. base_url must be "http://" + localhost, 127.0.0.1 or [::1], with an optional
// port and one optional trailing slash. Node also accepts https; the C++ service refuses it, because Portus has no
// wss:// client. Throws StartupError.
[[nodiscard]] std::string cernere_origin(std::string_view base_url);

}
