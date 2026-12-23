// Reading configuration files.
#include "runtime/small_file.hpp"

#include <stdexcept>

#include "support/temporary_directory.hpp"
#include "support/test.hpp"

using aedilis::runtime::read_small_file;

AEDILIS_TEST(a_small_file_is_read_as_it_is) {
	const aedilis::testing::TemporaryDirectory directory;
	directory.write("file", "a\r\nb");
	CHECK(read_small_file(directory.path() / "file", 4) == "a\r\nb");
	CHECK_THROWS_MESSAGE(read_small_file(directory.path() / "file", 3), std::runtime_error,
		"file is larger than 3 bytes");
	CHECK_THROWS_MESSAGE(read_small_file(directory.path() / "missing", 3), std::runtime_error,
		"file cannot be opened");
}
