#include <atomic>
#include <cstdio>
#include <exception>
#include <string>

#include "support/test.hpp"

namespace aedilis::testing {

namespace {

std::atomic<int> failures{0};

int run_cases(std::string_view filter) {
	int ran = 0;
	int failed = 0;
	for (const Case& test : registry()) {
		if (std::string_view(test.name).find(filter) == std::string_view::npos) continue;
		const int before = failures.load();
		try {
			test.run();
		} catch (const std::exception& error) {
			report_failure(test.name, 0, std::string("unexpected exception: ") + error.what());
		} catch (...) {
			report_failure(test.name, 0, "unexpected exception");
		}
		const bool passed = failures.load() == before;
		std::printf("%s %s\n", passed ? "ok  " : "FAIL", test.name);
		++ran;
		if (!passed) ++failed;
	}
	std::printf("\n%d tests, %d failed\n", ran, failed);
	// Selecting nothing is a mistake, not a success.
	return ran > 0 && failed == 0 ? 0 : 1;
}

}

std::vector<Case>& registry() {
	static std::vector<Case> cases;
	return cases;
}

void report_failure(const char* file, int line, std::string_view what) {
	failures.fetch_add(1);
	std::fprintf(stderr, "    FAILED %s:%d  %.*s\n", file, line, static_cast<int>(what.size()), what.data());
}

}

int main(int argc, char** argv) {
	return aedilis::testing::run_cases(argc > 1 ? argv[1] : "");
}
