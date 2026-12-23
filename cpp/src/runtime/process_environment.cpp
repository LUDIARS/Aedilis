#include "runtime/process_environment.hpp"

#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

#if defined(_WIN32)
#include <cstddef>
#include <cwchar>

#include "runtime/utf16_text.hpp"
#endif

namespace aedilis::runtime {

namespace {

#if defined(_WIN32)
std::optional<std::string> read_variable(std::string_view name) {
	// Names are ASCII constants (environment_names.hpp), so widening byte by byte is exact.
	std::wstring wide_name;
	wide_name.reserve(name.size());
	for (const char c : name) wide_name.push_back(static_cast<wchar_t>(static_cast<unsigned char>(c)));

	wchar_t* buffer = nullptr;
	std::size_t length = 0;
	const errno_t error = _wdupenv_s(&buffer, &length, wide_name.c_str());
	const std::unique_ptr<wchar_t, decltype(&std::free)> owned(buffer, &std::free);
	if (error != 0) throw std::system_error(error, std::generic_category(), "reading an environment variable");
	if (!owned) return std::nullopt;

	const std::size_t units = std::wcslen(owned.get());
	std::u16string utf16;
	utf16.reserve(units);
	for (std::size_t i = 0; i < units; ++i) utf16.push_back(static_cast<char16_t>(owned.get()[i]));
	return utf8_from_utf16(utf16);
}
#else
std::optional<std::string> read_variable(std::string_view name) {
	const std::string terminated(name);
	const char* value = std::getenv(terminated.c_str());
	if (value == nullptr) return std::nullopt;
	return std::string(value);
}
#endif

}

Environment capture_process_environment(std::span<const std::string_view> names) {
	Environment::Entries entries;
	for (const std::string_view name : names) {
		std::optional<std::string> value = read_variable(name);
		if (value) entries.insert_or_assign(std::string(name), std::move(*value));
	}
	return Environment(std::move(entries));
}

}
