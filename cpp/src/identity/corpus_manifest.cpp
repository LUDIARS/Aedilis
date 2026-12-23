#include "identity/corpus_manifest.hpp"

#include <string>
#include <utility>

#include "http/node_reply.hpp"

namespace aedilis::identity {

namespace {

constexpr std::string_view kVersion = "0.2.0";

// JSON.stringify(corpusManifest) of server/corpus.ts, byte for byte. The CTest aedilis_corpus_manifest_parity
// compares the two while the Node service exists.
constexpr std::string_view kManifest =
	R"json({"service":"aedilis","displayName":"Aedilis 施設予約","version":"0.2.0","corpusApi":2,"health":"/api/health","auth":"cernere-project-token","cernereProjectKey":"aedilis","data":[{"id":"facilities","path":"/api/facilities","scope":"local","title":"施設"},{"id":"reservations","path":"/api/reservations","scope":"local","title":"予約"},{"id":"reservation","path":"/api/reservations/:id","scope":"local","title":"予約 (個別)"},{"id":"facility-overlap","path":"/api/facilities/:id/overlap","scope":"local","title":"施設 重複可設定"}],"panels":[{"id":"reservations","kind":"declarative","title":"施設予約","icon":"📅","ui":{"descriptorVersion":1,"title":"施設予約","sections":[{"title":"新規予約","components":[{"type":"form","submit":{"dataId":"reservations","method":"POST","success":"予約しました"},"fields":[{"name":"facilityId","label":"施設","input":"select","required":true,"optionsSource":"facilities","optionsPath":"items","optionLabel":"name","optionValue":"id","optionDetail":[{"label":"場所","value":"{location}"},{"label":"定員","value":"{capacity}"}]},{"name":"startAt","label":"開始","input":"datetime","required":true},{"name":"endAt","label":"終了","input":"datetime","required":true},{"name":"purpose","label":"目的","input":"text","maxLength":200}]}]},{"title":"予約一覧","components":[{"type":"list","dataSource":"reservations","itemsPath":"items","itemKey":"id","empty":"予約はありません","item":{"title":"{facility_name}","subtitle":"{start_at|datetime}–{end_at|time}","body":"{purpose}","meta":"{owner_display_name}","actions":[{"label":"キャンセル","dataId":"reservation","method":"DELETE","params":{"id":"{id}"},"confirm":"この予約をキャンセルしますか?","success":"キャンセルしました"}],"edit":{"dataId":"reservation","method":"PATCH","params":{"id":"{id}"},"success":"更新しました","fields":[{"name":"startAt","label":"開始","input":"datetime","required":true},{"name":"endAt","label":"終了","input":"datetime","required":true},{"name":"purpose","label":"目的","input":"text","maxLength":200}]}}}]},{"title":"施設一覧","components":[{"type":"table","dataSource":"facilities","itemsPath":"items","columns":[{"header":"施設","value":"{name}"},{"header":"場所","value":"{location}"},{"header":"定員","value":"{capacity}"}],"rowActions":[{"label":"重複可","kind":"toggle","state":"{allowOverlap}","dataId":"facility-overlap","method":"POST","params":{"id":"{id}"},"body":{"allowOverlap":"{toggled}"},"requires":"admin"}]}]}]}}]})json";

static_assert(kManifest.find(R"("version":"0.2.0")") != std::string_view::npos && kVersion == "0.2.0",
	"the manifest bytes and kVersion must name the same version");

}

std::string_view corpus_manifest_version() noexcept {
	return kVersion;
}

std::string_view corpus_manifest_json() noexcept {
	return kManifest;
}

portus::RouteDef corpus_manifest_route() {
	auto handler = [](portus::RequestContext&) {
		return portus::Reply(200, std::string(kManifest), {{"Content-Type", http::kJsonContentType}});
	};
	return portus::RouteDef("GET", kCorpusManifestPath, std::move(handler), portus::Json::object(), "corpus manifest");
}

}
