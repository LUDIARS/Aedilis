#pragma once
// A directory under the system temporary directory, removed with its contents at the end of the test.
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include "portus/id.hpp"

namespace aedilis::testing {

class TemporaryDirectory {
public:
	TemporaryDirectory() : path_(std::filesystem::temp_directory_path() / ("aedilis-test-" + portus::uuidv4())) {
		std::filesystem::create_directories(path_);
	}
	~TemporaryDirectory() {
		std::error_code ignored;
		std::filesystem::remove_all(path_, ignored);
	}
	TemporaryDirectory(const TemporaryDirectory&) = delete;
	TemporaryDirectory& operator=(const TemporaryDirectory&) = delete;

	[[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

	void write(const std::string& name, std::string_view content) const {
		std::ofstream file(path_ / name, std::ios::binary);
		file << content;
		if (!file) throw std::runtime_error("cannot write the test file " + name);
	}

private:
	std::filesystem::path path_;
};

}
