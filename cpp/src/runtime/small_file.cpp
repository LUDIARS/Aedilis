#include "runtime/small_file.hpp"

#include <fstream>
#include <stdexcept>

namespace aedilis::runtime {

std::string read_small_file(const std::filesystem::path& path, std::size_t max_bytes) {
	std::ifstream file(path, std::ios::binary);
	if (!file) throw std::runtime_error("file cannot be opened");
	std::string bytes(max_bytes + 1, '\0');
	file.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
	if (file.bad()) throw std::runtime_error("file cannot be read");
	bytes.resize(static_cast<std::size_t>(file.gcount()));
	if (bytes.size() > max_bytes) {
		throw std::runtime_error("file is larger than " + std::to_string(max_bytes) + " bytes");
	}
	return bytes;
}

}
