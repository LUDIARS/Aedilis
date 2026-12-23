#include "meetings/body_fields.hpp"

#include <cmath>

#include "http/request_body.hpp"
#include "meetings/meeting_refusal.hpp"
#include "persistence/value_codec.hpp"
#include "portus/text.hpp"

namespace aedilis::meetings {

portus::Json object_body(const portus::RequestContext& ctx) {
	portus::Json body = http::json_body(ctx);
	static_cast<void>(require_object(body));
	return body;
}

const portus::Json& require_object(const portus::Json& value) {
	if (!value.is_object()) throw MeetingRefusal(400, "入力形式が不正です");
	return value;
}

std::string read_text(const portus::Json& value, std::size_t max_length, TextRule rule) {
	const std::string& text = value.as_string();
	const std::string_view trimmed = portus::ecma_trim(text);
	const bool is_missing = rule == TextRule::Required && trimmed.empty();
	if (!value.is_string() || is_missing || portus::utf16_length(text) > max_length) {
		throw MeetingRefusal(400, "文字数・必須項目を確認してください（最大" + std::to_string(max_length) + "文字）");
	}
	return std::string(trimmed);
}

std::int64_t read_revision(const portus::Json& value) {
	const double number = value.as_number();
	if (!(number >= 1) || number > static_cast<double>(persistence::kMaxSafeInteger) || std::trunc(number) != number) {
		throw MeetingRefusal(400, "版番号が不正です");
	}
	return static_cast<std::int64_t>(number);
}

}
