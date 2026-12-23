// Prints the manifest bytes for corpus_manifest_parity.mjs.
#include <cstdio>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#endif

#include "identity/corpus_manifest.hpp"

int main() {
#if defined(_WIN32)
	if (_setmode(_fileno(stdout), _O_BINARY) == -1) return 1;
#endif
	const std::string_view manifest = aedilis::identity::corpus_manifest_json();
	return std::fwrite(manifest.data(), 1, manifest.size(), stdout) == manifest.size() ? 0 : 1;
}
