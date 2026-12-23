#pragma once
// Failures of the Composite client. Port of @ludiars/cernere-composite at Cernere commit
// b2bc69cf2130c719fa4db3db9cdcf44f4c5f5836 (MIT, see LICENSE); server/vendor/cernere-composite/source-lock.json
// records the original files.
#include <stdexcept>
#include <string>

namespace aedilis::cernere {

// Cernere's answer or Aedilis' own check refused the operation. The messages are the SDK's fixed sentences; they
// never carry a token, a secret or a response body.
class CompositeError : public std::runtime_error {
public:
	using std::runtime_error::runtime_error;
};

// Cernere answered with a status other than 2xx.
class CompositeAuthorityError : public CompositeError {
public:
	explicit CompositeAuthorityError(int status)
		: CompositeError("Cernere service authority denied or unavailable (" + std::to_string(status) + ")"),
		  status_(status) {}

	[[nodiscard]] int status() const noexcept { return status_; }

private:
	int status_;
};

}
