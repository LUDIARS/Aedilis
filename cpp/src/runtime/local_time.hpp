#pragma once
// The time zone of the process, for date texts without an offset. Date.parse reads those as local time.
#include <cstdint>
#include <optional>

namespace aedilis::runtime {

// UTC milliseconds of a local date and time, given as if it were UTC (portus::LocalTimeToUtc). nullopt when the C
// library cannot convert it; on Windows that is everything before 1970 and after 3000. Where a clock change makes the time
// ambiguous or skips it, the library chooses, which can differ from JavaScript. Japan has no clock changes.
[[nodiscard]] std::optional<std::int64_t> local_time_to_utc(std::int64_t wall_ms);

}
