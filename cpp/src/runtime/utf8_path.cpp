#include "runtime/utf8_path.hpp"

namespace aedilis::runtime {

std::filesystem::path path_from_utf8(std::string_view utf8) {
	std::u8string units;
	units.reserve(utf8.size());
	for (const char c : utf8) units.push_back(static_cast<char8_t>(c));
	return std::filesystem::path(units);
}

std::string path_to_utf8(const std::filesystem::path& path) {
	const std::u8string units = path.u8string();
	std::string out;
	out.reserve(units.size());
	for (const char8_t c : units) out.push_back(static_cast<char>(c));
	return out;
}

}
