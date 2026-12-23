#include "runtime/meeting_runtime.hpp"

#include <string>
#include <utility>

#include "meetings/meeting_config.hpp"
#include "meetings/meeting_defaults.hpp"
#include "runtime/environment_names.hpp"

namespace aedilis::runtime {

namespace {

std::shared_ptr<meetings::MeetingSessions> make_sessions(const std::shared_ptr<cernere::CompositeClient>& composite) {
	return std::make_shared<meetings::MeetingSessions>(
		[composite](const std::string& code, const std::string& verifier) {
			return composite->exchange(code, verifier);
		},
		[composite](std::string_view action, const portus::Json& body) {
			return composite->call_service(action, body);
		});
}

}

MeetingRuntime::MeetingRuntime(const Environment& env, const std::filesystem::path& cwd,
	std::shared_ptr<persistence::SqlSession> database, std::shared_ptr<const facility::FacilitySource> facilities,
	CernereServices& cernere, portus::Logger log) {
	const meetings::MeetingConfig config =
		meetings::read_meeting_config(env, meetings::load_meeting_defaults(cwd));
	if (config.sends_notices) {
		notices_.emplace(
			meetings::NoticeDeliverySettings{
				.bot_token = std::string(env.non_blank(kEnvDiscordBotToken).value_or(std::string_view())),
				.public_origin = config.public_origin,
				.max_attempts = config.max_notice_attempts,
			},
			database, cernere.project_request(), log);
	}
	auto services = std::make_shared<meetings::MeetingServices>(meetings::MeetingServices{
		.database = std::move(database),
		.tokens = cernere.tokens(),
		.facilities = std::move(facilities),
		.booking_context_secret = std::string(env.get(kEnvBookingContextSecret).value_or(std::string_view())),
		.config = config,
		.ask_cernere = cernere.project_request(),
		.ask_concordia = &portus::fetch,
		.log = std::move(log),
	});
	// Set after make_shared, not in the initializer: clang's analyzer loses a shared_ptr made in an aggregate
	// temporary that is then moved, and reports it as leaked (cplusplus.NewDeleteLeaks).
	services->sessions = make_sessions(cernere.composite());
	services->rate = std::make_shared<meetings::RequestRate>();
	services_ = std::move(services);
}

MeetingRuntime::~MeetingRuntime() {
	stop();
}

void MeetingRuntime::start() {
	if (!notices_) return;
	notice_worker_.emplace(services_->config.notice_interval, [this] { notices_->deliver_due(); });
}

void MeetingRuntime::request_stop() noexcept {
	if (notices_) notices_->stop();
}

void MeetingRuntime::stop() {
	request_stop();
	if (notice_worker_) notice_worker_->stop();
	services_->sessions->close();
}

}
