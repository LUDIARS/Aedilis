// What everybody may read (test/meeting-facilities.test.ts, test/meeting-participation.test.ts).
#include "support/meeting_fixture.hpp"
#include "support/test.hpp"

using namespace aedilis::testing;

AEDILIS_TEST(the_public_settings_hold_no_secret) {
	MeetingFixture service;
	service.services->config.google_client_id = "shared-client";
	service.services->config.cernere_client_id = "aedilis-client";
	service.services->config.cernere_public_url = "https://cernere.example";
	const portus::Reply reply = service.send({.path = "/config"});
	CHECK(reply.status == 200);
	CHECK(reply.body == R"({"publicUrl":"https://ae.example","googleClientId":"shared-client","discordEnabled":false,)"
		R"("cernereUrl":"https://cernere.example","cernereClientId":"aedilis-client"})");
}

AEDILIS_TEST(everybody_reads_the_names_of_the_facilities) {
	MeetingFixture service;
	const portus::Reply reply = service.send({.path = "/facilities"});
	CHECK(reply.status == 200);
	CHECK(reply.body == R"({"items":[{"id":"room","name":"Meeting room"}]})");
}
