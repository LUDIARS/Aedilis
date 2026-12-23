#pragma once
// Everything that GLab reaches with a delegation, over the same in-memory tables: the meetings of MeetingFixture,
// managed Meet of MeetFixture, and the facility "room", which takes one booking at a time. Local time is UTC.
#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "facility/facility.hpp"
#include "glab/glab_services.hpp"
#include "portus/json.hpp"
#include "support/api_call.hpp"
#include "support/fake_delegations.hpp"
#include "support/meet_fixture.hpp"
#include "support/meeting_fixture.hpp"

namespace aedilis::testing {

// The master with "room" ("Room").
class OneRoom final : public facility::FacilitySource {
public:
	[[nodiscard]] std::string_view source_name() const noexcept override { return "fixture"; }
	[[nodiscard]] std::vector<facility::Facility> list() const override;
	[[nodiscard]] std::optional<facility::Facility> find(std::string_view id) const override;

	// Called before every answer. May be empty.
	std::function<void()> on_lookup;
};

class GlabFixture {
public:
	GlabFixture();
	GlabFixture(const GlabFixture&) = delete;	// the services refer to this object
	GlabFixture& operator=(const GlabFixture&) = delete;

	// The call as GLab sends it for the user: with their groups, signed, and with Cernere's approval. The path is the
	// one after "/api/integrations/glab". action is the name of the operation in Cernere.
	ApiCall prepare(const std::string& action, const std::string& user_id, ApiCall call,
		const portus::Json& groups = portus::Json::array());
	// The answer to a call as it is.
	portus::Reply deliver(ApiCall call);
	portus::Reply send(const std::string& action, const std::string& user_id, ApiCall call,
		const portus::Json& groups = portus::Json::array()) {
		return deliver(prepare(action, user_id, std::move(call), groups));
	}
	// End the connection of the call that is being answered.
	void disconnect() { disconnected_->store(true); }

	MeetFixture meet;
	MeetingFixture meetings;
	std::shared_ptr<MeetingTables> tables = meet.tables;
	FakeDelegations authority;
	std::shared_ptr<OneRoom> room = std::make_shared<OneRoom>();
	std::shared_ptr<MemoryLogSink> log = std::make_shared<MemoryLogSink>();
	std::shared_ptr<glab::GlabServices> services;

private:
	std::shared_ptr<std::atomic<bool>> disconnected_ = std::make_shared<std::atomic<bool>>(false);
};

}
