#include "checkin/attendance.hpp"

#include <array>
#include <cstddef>
#include <utility>

namespace aedilis::checkin {

namespace {

template<class Value>
using Word = std::pair<Value, std::string_view>;

constexpr std::array<Word<CheckinMethod>, 7> kMethods = {{
	{CheckinMethod::Face, "face"},
	{CheckinMethod::FacePassive, "face_passive"},
	{CheckinMethod::Passkey, "passkey"},
	{CheckinMethod::StaffOverride, "staff_override"},
	{CheckinMethod::Session, "session"},
	{CheckinMethod::Password, "password"},
	{CheckinMethod::Gps, "gps"},
}};

constexpr std::array<Word<Assurance>, 4> kAssurances = {{
	{Assurance::Low, "low"},
	{Assurance::Medium, "medium"},
	{Assurance::High, "high"},
	{Assurance::Manual, "manual"},
}};

// Every enumerator is in its table.
template<class Table, class Value>
std::string_view word_of(const Table& table, Value value) noexcept {
	for (const auto& [known, text] : table) {
		if (known == value) return text;
	}
	return {};
}

template<class Value, std::size_t Size>
std::optional<Value> value_of(const std::array<Word<Value>, Size>& table, std::string_view text) noexcept {
	for (const auto& [value, known] : table) {
		if (known == text) return value;
	}
	return std::nullopt;
}

}

std::string_view to_text(CheckinMethod method) noexcept {
	return word_of(kMethods, method);
}

std::string_view to_text(Assurance assurance) noexcept {
	return word_of(kAssurances, assurance);
}

std::optional<CheckinMethod> checkin_method_from(std::string_view text) noexcept {
	return value_of(kMethods, text);
}

std::optional<Assurance> assurance_from(std::string_view text) noexcept {
	return value_of(kAssurances, text);
}

}
