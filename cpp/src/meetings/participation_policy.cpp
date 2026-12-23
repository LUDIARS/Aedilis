#include "meetings/participation_policy.hpp"

#include "meetings/meeting_refusal.hpp"

namespace aedilis::meetings {

void require_registered_organizer(const MeetingActor& actor) {
	if (!actor.user_id()) throw MeetingRefusal(401, "会議の作成にはCernereへの登録・ログインが必要です");
}

void require_responder(bool accepts_guests, const MeetingActor& actor) {
	if (!accepts_guests && !actor.user_id()) {
		throw MeetingRefusal(401, "この会議に回答するにはCernereへのログインが必要です");
	}
}

bool resolve_guest_setting(std::optional<bool> requested, booking_access::Visibility visibility, bool current) {
	const bool is_public = visibility == booking_access::Visibility::Public;
	if (requested == true && !is_public) {
		throw MeetingRefusal(400,
			"ログインなしの回答は、公開範囲が「URLを知っている人」の会議だけ受け付けられます");
	}
	return is_public && requested.value_or(current);
}

}
