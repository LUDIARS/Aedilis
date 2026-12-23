#pragma once
// Where an authorization goes on after Google (meet.md §7.5). The two forms never meet: our callback does not finish
// an attempt from GLab, and GLab does not finish one from our page.
#include <optional>
#include <string>
#include <string_view>

namespace aedilis::meet {

// The page to show: the meeting page the browser came from, and the list of meetings for anything else.
[[nodiscard]] std::string page_return_path(std::string_view asked);

// The address at GLab that Google sends the code to, as a return path.
[[nodiscard]] std::string glab_return_path(std::string_view redirect_uri);
// That address, or nullopt for a return path to one of our pages.
[[nodiscard]] std::optional<std::string> glab_redirect_uri(std::string_view return_path);
// Whether the attempt was started somewhere else than on our page.
[[nodiscard]] bool is_external_return(std::string_view return_path) noexcept;

}
