#pragma once
// A read-only snapshot of the environment variables Aedilis reads (runtime.md §6).
// Unset and empty are distinct (`AEDILIS_PORT=""` means port 0, unset means 17502).
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace aedilis::runtime {

// Values are UTF-8 as Excubitor injected them. Some hold secrets (CERNERE_PROJECT_CLIENT_SECRET,
// AEDILIS_DATABASE_URL): never write a value to a log, a response or an exception message.
// Thread-safety: thread-compatible (immutable after construction).
class Environment {
public:
	using Entries = std::map<std::string, std::string, std::less<>>;

	Environment() = default;
	explicit Environment(Entries entries);

	// The value as injected, or nullopt when the variable is unset. The view borrows this snapshot.
	[[nodiscard]] std::optional<std::string_view> get(std::string_view name) const;

	// The value with ECMAScript whitespace trimmed (String.prototype.trim), or nullopt when the
	// variable is unset or blank. This is Node's `env[name]?.trim()` read as a truthy string.
	[[nodiscard]] std::optional<std::string_view> non_blank(std::string_view name) const;

	[[nodiscard]] bool operator==(const Environment& other) const = default;

private:
	Entries entries_;
};

}
