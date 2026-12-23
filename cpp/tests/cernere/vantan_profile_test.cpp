// The GLab student profile from Cernere's columns (auth.md §7.7, §9.3).
#include "cernere/vantan_profile.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "support/test.hpp"

namespace {

using namespace aedilis::cernere;
using portus::Json;

double grade_of(Json grade) {
	return translate_vantan_profile(Json::object({{"name", "a"}, {"grade", std::move(grade)}}))->grade;
}

}

AEDILIS_TEST(vantan_profile_is_translated) {
	const auto profile = translate_vantan_profile(Json::object({{"department_name", "ゲーム学部"}, {"grade", 2},
		{"name", "山田太郎"}, {"desired_job", "ゲームプログラマー"}}));
	CHECK(profile == (VantanUserProfile{"ゲーム学部", 2, "山田太郎", "ゲームプログラマー"}));
	const auto partial = translate_vantan_profile(
		Json::object({{"department_name", "CG学部"}, {"grade", "3"}, {"name", "鈴木花子"}}));
	CHECK(partial == (VantanUserProfile{"CG学部", 3, "鈴木花子", std::nullopt}));
}

AEDILIS_TEST(vantan_profile_without_any_value_is_absent) {
	CHECK(!translate_vantan_profile(Json::object(
		{{"department_name", Json()}, {"grade", Json()}, {"name", Json()}, {"desired_job", Json()}})));
	CHECK(!translate_vantan_profile(Json::object()));
	CHECK(!translate_vantan_profile(Json()));
	CHECK(!translate_vantan_profile("nope"));
}

AEDILIS_TEST(vantan_grade_that_is_not_a_number_is_zero) {
	CHECK(grade_of(" 2 ") == 2);
	CHECK(grade_of("") == 0);
	CHECK(grade_of("second") == 0);
	CHECK(grade_of("Infinity") == 0);
	CHECK(grade_of(Json()) == 0);
}

AEDILIS_TEST(vantan_profile_is_requested_from_the_glab_project) {
	std::string requested;
	const ProjectRequest request = [&requested](std::string_view module, std::string_view action, const Json& payload) {
		requested = std::string(module) + "." + std::string(action) + " " + payload.dump();
		return Json::object({{"name", "山田太郎"}});
	};
	CHECK(get_vantan_user_profile(request, "user-42")->name == "山田太郎");
	CHECK(requested == R"(managed_project.get_user_data {"userId":"user-42","targetProjectKey":"glab",)"
		R"("columns":["department_name","grade","name","desired_job"]})");
	requested.clear();
	CHECK_THROWS_MESSAGE(get_vantan_user_profile(request, " "), ProjectRequestError,
		"getVantanUserProfile: userId is required");
	CHECK(requested.empty());
}
