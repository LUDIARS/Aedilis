#pragma once
// PostgreSQL's text results as typed rows, with the type parsers of Node's pg (runtime.md §3.4).
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "persistence/row.hpp"
#include "portus/db.hpp"

namespace aedilis::persistence {

// Number.MAX_SAFE_INTEGER
inline constexpr std::int64_t kMaxSafeInteger = 9007199254740991;

// PostgreSQL type OIDs (pg_type.dat).
inline constexpr std::uint32_t kOidBool = 16;
inline constexpr std::uint32_t kOidName = 19;
inline constexpr std::uint32_t kOidInt8 = 20;
inline constexpr std::uint32_t kOidInt2 = 21;
inline constexpr std::uint32_t kOidInt4 = 23;
inline constexpr std::uint32_t kOidText = 25;
inline constexpr std::uint32_t kOidFloat4 = 700;
inline constexpr std::uint32_t kOidFloat8 = 701;
inline constexpr std::uint32_t kOidVarchar = 1043;
inline constexpr std::uint32_t kOidNumeric = 1700;

// One value. numeric stays text, as in Node. Throws std::range_error "Database integer exceeds supported range"
// for an integer outside ±kMaxSafeInteger, and std::runtime_error for malformed text or for a type the service
// does not use (json, timestamps, …), which Node would hand over in a form this layer does not have.
[[nodiscard]] Cell decode_cell(const std::optional<std::string>& text, std::uint32_t type_oid);

// Every row of a command. Throws what decode_cell throws.
[[nodiscard]] std::vector<Row> decode_rows(const portus::DbCommandResult& result);

}
