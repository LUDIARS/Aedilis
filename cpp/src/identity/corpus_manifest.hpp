#pragma once
// The Corpus service manifest served at GET /.well-known/corpus-service.json (runtime.md §2.5, appendix B;
// the C++ twin of server/corpus.ts). The bytes are fixed: JSON.stringify(corpusManifest) of the Node service.
#include <string_view>

#include "portus/http.hpp"

namespace aedilis::identity {

inline constexpr const char* kCorpusManifestPath = "/.well-known/corpus-service.json";

// The manifest "version", which /api/health also reports. As in Node it is the manifest's own value,
// kept apart from package.json (runtime.md §10.4-17).
[[nodiscard]] std::string_view corpus_manifest_version() noexcept;

// The exact manifest bytes (UTF-8, no whitespace, no trailing newline, Japanese text and the emoji unescaped).
[[nodiscard]] std::string_view corpus_manifest_json() noexcept;

// GET → 200 application/json with corpus_manifest_json(). No authentication; nothing from the request is read.
[[nodiscard]] portus::RouteDef corpus_manifest_route();

}
