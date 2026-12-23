// URLSearchParams.toString() (meet.md §7.3).
#include "http/form_text.hpp"

#include "support/test.hpp"

using aedilis::http::form_text;

AEDILIS_TEST(form_text_is_written_like_url_search_params) {
	CHECK(form_text({}).empty());
	CHECK(form_text({{"a", "1"}, {"b", ""}}) == "a=1&b=");
	CHECK(form_text({{"q", "Az09*-._ ~!'()&=+/%"}}) == "q=Az09*-._+%7E%21%27%28%29%26%3D%2B%2F%25");
	CHECK(form_text({{"名", "é"}}) == "%E5%90%8D=%C3%A9");
}
