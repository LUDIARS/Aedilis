// Making a space once (meet.md §7.11, §9.1).
#include "meet/space_provisioner.hpp"

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "meetings/meeting_refusal.hpp"
#include "persistence/db_error.hpp"
#include "support/fake_google.hpp"
#include "support/google_token_vault.hpp"
#include "support/meeting_tables.hpp"
#include "support/refusal.hpp"
#include "support/test.hpp"

namespace {

using namespace aedilis::meet;
using aedilis::testing::FakeGoogle;
using aedilis::testing::google_token;
using aedilis::testing::GoogleCall;
using aedilis::testing::GoogleTokenVault;
using aedilis::testing::refusal_of;
using portus::Json;

const SpaceOwner kMeeting{SpaceKind::Meeting, "poll"};

constexpr const char* kNotConnected = "503 Googleへの接続結果を確認できませんでした";
constexpr const char* kNotKnown =
	"409 Meet作成結果が不明です。重複作成を防ぐため管理者の確認が必要です";
constexpr const char* kMakingASpace = "POST https://meet.googleapis.com/v2/spaces";

// A meeting without a space; "organizer" hosts and "creator" asks.
class Case {
public:
	Case() {
		vault.tokens["organizer"] = google_token("host@example.com", true);
		vault.tokens["creator"] = google_token("creator@gmail.com");
		restart();
	}

	// Another process: it knows only what is in the database.
	void restart() {
		auto tokens = std::make_shared<GoogleTokens>(vault.function(), google.function(), "client", "client-secret");
		provisioner = std::make_unique<SpaceProvisioner>(tables, std::move(tokens), MeetApi(google.function()));
	}

	[[nodiscard]] SpaceRequest request(std::string creator_id = "creator") const {
		return {
			.owner = kMeeting,
			.creator_id = std::move(creator_id),
			.choose_organizer = [this](aedilis::persistence::SqlSession&) { return organizer; },
			.is_creator_only = true,
			.needs_creator_account = true,
			.operation = operation,
		};
	}
	[[nodiscard]] std::string ensure() { return provisioner->ensure_space(request()).dump(); }
	[[nodiscard]] std::string refusal() {
		return refusal_of([this] { return provisioner->ensure_space(request()); });
	}
	// The stored status, or "" without a space.
	[[nodiscard]] std::string status() const {
		const auto found = tables->meet.spaces.find(kMeeting);
		return found == tables->meet.spaces.end() ? "" : found->second.status;
	}

	std::shared_ptr<aedilis::testing::MeetingTables> tables = std::make_shared<aedilis::testing::MeetingTables>();
	GoogleTokenVault vault;
	FakeGoogle google;
	std::optional<std::string> organizer = "organizer";
	MeetOperation operation;
	std::unique_ptr<SpaceProvisioner> provisioner;
};

}

AEDILIS_TEST(a_space_is_made_set_up_and_kept) {
	Case one;
	const std::string ready = R"({"status":"ready","url":"https://meet.google.com/abc-x"})";
	CHECK(one.ensure() == ready);
	CHECK(one.google.steps() == "POST:spaces PATCH:space-1 GET:members POST:members");
	CHECK(one.ensure() == ready);
	CHECK(one.google.calls.size() == 4);
	const StoredSpace& stored = one.tables->meet.spaces.at(kMeeting);
	CHECK(stored.organizer_id == "organizer");
	CHECK(stored.creator_id == "creator");
	CHECK(stored.name == "spaces/space-1");
	CHECK(refusal_of([&one] { return one.provisioner->ensure_space(one.request("other")); })
		== "403 Meetを作成したCrアカウントで操作してください");
}

AEDILIS_TEST(setting_up_goes_on_with_the_same_space) {
	Case one;
	one.google.before_answer = [](const GoogleCall& call) {
		if (call.request.method == "PATCH") throw portus::FetchError("lost");
	};
	CHECK(one.refusal() == kNotConnected);
	CHECK(one.status() == kSpaceConfiguring);
	CHECK(space_json(one.tables->meet.spaces.at(kMeeting)).dump() == R"({"status":"configuring"})");

	one.google.before_answer = nullptr;
	one.restart();
	CHECK(one.ensure() == R"({"status":"ready","url":"https://meet.google.com/abc-x"})");
	CHECK(one.google.space_count() == 1);
}

AEDILIS_TEST(a_lost_creation_is_never_repeated) {
	Case one;
	one.google.before_answer = [](const GoogleCall& call) {
		if (call.name == kMakingASpace) throw portus::FetchError("lost");
	};
	CHECK(one.refusal() == kNotConnected);
	CHECK(one.status() == kSpaceUncertain);
	one.google.before_answer = nullptr;
	one.restart();
	CHECK(one.refusal() == kNotKnown);
	CHECK(one.google.calls.size() == 1);
}

AEDILIS_TEST(a_process_that_ended_while_asking_leaves_an_unknown_space) {
	Case one;
	one.tables->meet.spaces[kMeeting] =
		{"organizer", "creator", std::nullopt, std::nullopt, std::string(kSpaceCreating)};
	CHECK(one.refusal() == kNotKnown);
	CHECK(one.google.calls.empty());
}

AEDILIS_TEST(two_requests_do_not_make_two_spaces) {
	Case one;
	std::string second;
	one.google.before_answer = [&one, &second](const GoogleCall& call) {
		if (call.name == kMakingASpace) second = one.refusal();
	};
	CHECK(one.ensure().contains("ready"));
	CHECK(second == "409 Meetを設定中です。少し待って再読込してください");
	CHECK(one.google.space_count() == 1);
	one.google.before_answer = nullptr;
	CHECK(one.ensure().contains("ready"));	// the space is free again
}

AEDILIS_TEST(another_process_wins_before_google_is_asked) {
	Case one;
	int checks = 0;
	// The last check before the intention is stored: the other process stores its own right then.
	one.operation.assert_current = [&one, &checks] {
		if (++checks == 4) {
			one.tables->meet.spaces[kMeeting] =
				{"organizer", "creator", std::nullopt, std::nullopt, std::string(kSpaceCreating)};
		}
	};
	bool is_refused = false;
	try {
		static_cast<void>(one.ensure());
	} catch (const aedilis::persistence::DatabaseError&) {
		is_refused = true;
	}
	CHECK(is_refused);
	CHECK(one.google.calls.empty());
	CHECK(one.status() == kSpaceCreating);
}

AEDILIS_TEST(a_creator_without_google_may_be_left_out) {
	Case one;
	one.vault.tokens.erase("creator");
	CHECK(one.refusal() == "409 Googleアカウントを確認してください");
	CHECK(one.status().empty());
	SpaceRequest request = one.request();
	request.needs_creator_account = false;
	CHECK(one.provisioner->ensure_space(request).at("status").as_string() == kSpaceReady);
	CHECK(one.google.steps() == "POST:spaces PATCH:space-1");
}

AEDILIS_TEST(a_host_who_asks_is_not_added_again) {
	Case one;
	one.vault.tokens["creator"] = google_token("Host@Example.com");
	CHECK(one.ensure().contains("ready"));
	CHECK(one.google.steps() == "POST:spaces PATCH:space-1");
}

AEDILIS_TEST(a_space_needs_a_host_and_keeps_the_first_one) {
	Case one;
	one.organizer = std::nullopt;
	CHECK(one.refusal() == "409 組織の代表者または管理者によるGoogle認可が必要です");
	CHECK(one.status().empty());
	one.tables->meet.spaces[kMeeting] =
		{"organizer", "creator", "spaces/space-9", "https://meet.google.com/old", std::string(kSpaceConfiguring)};
	CHECK(one.ensure() == R"({"status":"ready","url":"https://meet.google.com/old"})");
	CHECK(one.google.space_count() == 0);
}

AEDILIS_TEST(a_space_google_made_is_kept_when_the_request_ends) {
	Case one;
	bool is_current = true;
	one.operation.assert_current = [&is_current] {
		if (!is_current) throw aedilis::meetings::MeetingRefusal(403, "revoked");
	};
	one.google.before_answer = [&is_current](const GoogleCall&) { is_current = false; };
	CHECK(one.refusal() == "403 revoked");
	CHECK(one.google.calls.size() == 1);
	CHECK(one.status() == kSpaceConfiguring);
	CHECK(one.tables->meet.spaces.at(kMeeting).name == "spaces/space-1");

	one.google.before_answer = nullptr;
	is_current = true;
	CHECK(one.ensure().contains("ready"));
	CHECK(one.google.space_count() == 1);
}

AEDILIS_TEST(nothing_is_stored_for_a_request_that_ended_before) {
	Case one;
	const auto ask_cernere = one.vault.function();
	bool is_current = true;
	one.operation.assert_current = [&is_current] {
		if (!is_current) throw aedilis::meetings::MeetingRefusal(403, "revoked");
	};
	auto tokens = std::make_shared<GoogleTokens>(
		[&](std::string_view module, std::string_view action, const Json& payload) {
			is_current = false;	// the rights end while Cernere is asked about the creator
			return ask_cernere(module, action, payload);
		}, one.google.function(), "client", "client-secret");
	SpaceProvisioner provisioner(one.tables, std::move(tokens), MeetApi(one.google.function()));
	CHECK(refusal_of([&] { return provisioner.ensure_space(one.request()); }) == "403 revoked");
	CHECK(one.google.calls.empty());
	CHECK(one.tables->meet.spaces.empty());
}
