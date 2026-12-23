#include "meet/space_provisioner.hpp"

#include <utility>

#include "meetings/meeting_refusal.hpp"
#include "portus/util.hpp"

namespace aedilis::meet {

namespace {

using meetings::MeetingRefusal;

// Refuse to go on with a space that the request may not, or nobody can.
void require_continuable(const StoredSpace& space, const SpaceRequest& request) {
	if (request.is_creator_only && space.creator_id != request.creator_id) {
		throw MeetingRefusal(403, "Meetを作成したCrアカウントで操作してください");
	}
	if (!space.is_ready() && space.name.value_or("").empty()) {
		throw MeetingRefusal(409, "Meet作成結果が不明です。重複作成を防ぐため管理者の確認が必要です");
	}
}

}

class SpaceProvisioner::Claim {
public:
	Claim(SpaceProvisioner& provisioner, const SpaceOwner& owner) : provisioner_(provisioner), owner_(owner) {
		const std::scoped_lock lock(provisioner_.mutex_);
		if (!provisioner_.claimed_.insert(owner_).second) {
			throw MeetingRefusal(409, "Meetを設定中です。少し待って再読込してください");
		}
	}
	~Claim() {
		const std::scoped_lock lock(provisioner_.mutex_);
		provisioner_.claimed_.erase(owner_);
	}
	Claim(const Claim&) = delete;
	Claim& operator=(const Claim&) = delete;

private:
	SpaceProvisioner& provisioner_;
	const SpaceOwner& owner_;
};

SpaceProvisioner::SpaceProvisioner(std::shared_ptr<persistence::SqlSession> database,
	std::shared_ptr<GoogleTokens> tokens, MeetApi api)
	: database_(std::move(database)), tokens_(std::move(tokens)), api_(std::move(api)) {}

portus::Json SpaceProvisioner::ensure_space(const SpaceRequest& request) {
	const Claim claim(*this, request.owner);
	return advance(request);
}

portus::Json SpaceProvisioner::advance(const SpaceRequest& request) const {
	const MeetOperation& operation = request.operation;
	operation.assert_current();
	const std::optional<StoredSpace> space = find_space(*database_, request.owner);
	if (space) require_continuable(*space, request);
	if (space && space->is_ready()) return space_json(space);

	const std::string organizer_id = organizer_of(space, request);
	const std::optional<std::string> creator_email = request.needs_creator_account
		? std::optional(tokens_->email(request.creator_id)) : tokens_->find_email(request.creator_id);
	operation.assert_current();
	const std::string token = tokens_->access_token(organizer_id);
	operation.assert_current();
	const std::string organizer_email = tokens_->email(organizer_id);

	const std::string name = space ? *space->name : make_space(request, organizer_id, token);
	// The host needs no second role in their own space.
	const bool needs_cohost =
		creator_email && portus::to_lower(*creator_email) != portus::to_lower(organizer_email);
	api_.configure_space(token, name, needs_cohost ? creator_email : std::nullopt, operation);
	operation.assert_current();
	store_space_status(*database_, request.owner, kSpaceReady, portus::now_ms());
	return space_json(find_space(*database_, request.owner));
}

std::string SpaceProvisioner::organizer_of(const std::optional<StoredSpace>& space,
	const SpaceRequest& request) const {
	std::string organizer_id =
		space ? space->organizer_id : request.choose_organizer(*database_).value_or("");
	if (organizer_id.empty()) throw MeetingRefusal(409, "組織の代表者または管理者によるGoogle認可が必要です");
	return organizer_id;
}

std::string SpaceProvisioner::make_space(const SpaceRequest& request, const std::string& organizer_id,
	const std::string& token) const {
	request.operation.assert_current();
	// Another process that got here first has stored its row, and this insertion fails.
	insert_space(*database_, request.owner, organizer_id, request.creator_id, portus::now_ms());
	try {
		const GoogleSpace made = api_.create_space(token, request.operation);
		// Kept even if the request may not go on any more: otherwise nobody would know of the space.
		store_made_space(*database_, request.owner, made, portus::now_ms());
		return made.name;
	} catch (...) {
		store_space_status(*database_, request.owner, kSpaceUncertain, portus::now_ms());
		throw;
	}
}

}
