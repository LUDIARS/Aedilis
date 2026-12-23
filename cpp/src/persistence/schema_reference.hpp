#pragma once
// The columns the service needs, checked at startup (runtime.md appendix A.2). The service never creates or alters
// them: the tables come from the data transfer (scripts/site/postgres-transfer.mjs).
// When a column is added, change this table, the transfer's TABLES and the Node schema together.
#include <span>
#include <string_view>

namespace aedilis::persistence {

// Names as in information_schema.columns.
struct SchemaColumn {
	std::string_view table;
	std::string_view column;
	std::string_view udt;
};

// 130 columns of 21 tables.
[[nodiscard]] std::span<const SchemaColumn> service_schema() noexcept;

}
