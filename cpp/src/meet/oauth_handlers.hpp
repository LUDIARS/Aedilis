#pragma once
// /status and /oauth: connecting Google accounts (meet.md §2.1–§2.4). Each is a MeetHandler.
#include "meet/meet_request.hpp"

namespace aedilis::meet {

// Whether the caller's account is connected, and who hosts the spaces. Organizations appear only to the people who
// represent them.
[[nodiscard]] portus::Reply get_status(const MeetServices& services, MeetRequest& request);

[[nodiscard]] portus::Reply post_oauth_start(const MeetServices& services, MeetRequest& request);
// For GLab, which has got the code from Google.
[[nodiscard]] portus::Reply post_oauth_completion(const MeetServices& services, MeetRequest& request);
// For the browser that Google sends back to us.
[[nodiscard]] portus::Reply get_oauth_callback(const MeetServices& services, MeetRequest& request);

}
