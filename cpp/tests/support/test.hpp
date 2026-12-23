#pragma once
// The one test frame of the Aedilis C++ tests (no framework dependency). Cases register themselves; main() runs
// all of them, or those whose name contains the first argument.
#include <string>
#include <string_view>
#include <vector>

namespace aedilis::testing {

struct Case {
	const char* name;
	void (*run)();
};

std::vector<Case>& registry();
void report_failure(const char* file, int line, std::string_view what);

struct Registrar {
	Registrar(const char* name, void (*run)()) { registry().push_back({name, run}); }
};

}

#define AEDILIS_TEST(name)                                                                  \
	static void test_##name();                                                              \
	static const ::aedilis::testing::Registrar registrar_##name(#name, &test_##name);       \
	static void test_##name()

#define CHECK(condition)                                                                    \
	do {                                                                                    \
		if (!(condition)) ::aedilis::testing::report_failure(__FILE__, __LINE__, #condition); \
	} while (false)

// Expect expression to throw exactly an exception caught as type whose what() equals message.
#define CHECK_THROWS_MESSAGE(expression, type, message)                                     \
	do {                                                                                    \
		bool caught = false;                                                                \
		try {                                                                               \
			static_cast<void>(expression);                                                  \
		} catch (const type& error) {                                                       \
			caught = true;                                                                  \
			if (std::string_view(error.what()) != std::string_view(message))                \
				::aedilis::testing::report_failure(__FILE__, __LINE__, error.what());       \
		}                                                                                   \
		if (!caught) ::aedilis::testing::report_failure(__FILE__, __LINE__, "no " #type ": " #expression); \
	} while (false)
