#pragma once
// A configuration problem found before the service starts any database, HTTP or outbound work.
// The message is a fixed sentence that names variables only; it never carries an environment value,
// so it can go to standard error and the Vestigium log as it is.
#include <stdexcept>

namespace aedilis::runtime {

class StartupError : public std::runtime_error {
public:
	using std::runtime_error::runtime_error;
};

}
