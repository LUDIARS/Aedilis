#include "meet/google_http.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "http/external_json.hpp"
#include "meetings/meeting_refusal.hpp"
#include "portus/text.hpp"
#include "portus/util.hpp"

namespace aedilis::meet {

namespace {

constexpr int kTimeoutMs = 15000;
constexpr std::size_t kMaxResponseBytes = 1024 * 1024;
constexpr http::JsonLimits kAnswerLimits{.max_bytes = 3 * kMaxResponseBytes, .max_values = 65536, .max_depth = 32};

int time_left(const MeetOperation& operation) {
	if (!operation.expires_at) return kTimeoutMs;
	return static_cast<int>(
		std::clamp<std::int64_t>(*operation.expires_at - portus::now_ms(), 1, kTimeoutMs));
}

portus::FetchResponse send(const http::HttpCall& call, const std::string& url, const portus::FetchRequest& request) {
	try {
		return call(url, request);
	} catch (const portus::FetchError&) {
		throw meetings::MeetingRefusal(503, "Googleへの接続結果を確認できませんでした");
	}
}

}

portus::Json google_json(const http::HttpCall& call, const std::string& url, portus::FetchRequest request,
	const MeetOperation& operation) {
	request.timeout_ms = time_left(operation);
	request.max_response_bytes = kMaxResponseBytes;
	request.cancel = operation.cancel;
	const portus::FetchResponse response = send(call, url, request);
	if (!response.ok()) {
		throw meetings::MeetingRefusal(503,
			"Googleの認可・設定を確認してください（HTTP " + std::to_string(response.status) + "）");
	}
	try {
		return http::parse_external_json(portus::utf8_decode_lossy(response.body), kAnswerLimits);
	} catch (const portus::JsonError&) {
		throw meetings::MeetingRefusal(503, "Googleの応答を確認できませんでした");
	}
}

}
