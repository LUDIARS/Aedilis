// UTF-16 to UTF-8 of Windows environment values.
#include "runtime/utf16_text.hpp"

#include "runtime/utf8_path.hpp"
#include "support/test.hpp"

using aedilis::runtime::utf8_from_utf16;

AEDILIS_TEST(utf16_encodes_each_length_of_utf8) {
	CHECK(utf8_from_utf16(u"").empty());
	CHECK(utf8_from_utf16(u"aZ~") == "aZ~");
	CHECK(utf8_from_utf16(u"\u00e9") == "\xC3\xA9");
	CHECK(utf8_from_utf16(u"\u4e88\u7d04") == "\xE4\xBA\x88\xE7\xB4\x84");
	CHECK(utf8_from_utf16(u"\U0001F4C5") == "\xF0\x9F\x93\x85");
}

AEDILIS_TEST(utf16_replaces_unpaired_surrogates) {
	const std::u16string high_alone = {char16_t{0xD83D}, u'a'};
	const std::u16string low_alone = {char16_t{0xDCC5}};
	const std::u16string high_at_end = {u'a', char16_t{0xD83D}};
	CHECK(utf8_from_utf16(high_alone) == "\xEF\xBF\xBD" "a");
	CHECK(utf8_from_utf16(low_alone) == "\xEF\xBF\xBD");
	CHECK(utf8_from_utf16(high_at_end) == "a\xEF\xBF\xBD");
}

AEDILIS_TEST(utf8_paths_round_trip) {
	const std::string name = "\xE4\xBA\x88\xE7\xB4\x84.json";
	CHECK(aedilis::runtime::path_to_utf8(aedilis::runtime::path_from_utf8(name)) == name);
}
