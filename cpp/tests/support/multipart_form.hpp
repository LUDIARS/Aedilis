#pragma once
// A multipart/form-data body as a browser sends it.
#include <string>
#include <string_view>

namespace aedilis::testing {

inline constexpr std::string_view kMultipartType = "multipart/form-data; boundary=----aedilis-test";

class MultipartForm {
public:
	MultipartForm& field(std::string_view name, std::string_view value) {
		return part("name=\"" + std::string(name) + "\"", {}, value);
	}

	MultipartForm& file(std::string_view name, std::string_view content_type, std::string_view content) {
		return part("name=\"" + std::string(name) + "\"; filename=\"photo\"", content_type, content);
	}

	[[nodiscard]] std::string body() const { return parts_ + "------aedilis-test--\r\n"; }

private:
	MultipartForm& part(const std::string& disposition, std::string_view content_type, std::string_view content) {
		parts_ += "------aedilis-test\r\nContent-Disposition: form-data; " + disposition + "\r\n";
		if (!content_type.empty()) parts_.append("Content-Type: ").append(content_type).append("\r\n");
		parts_.append("\r\n").append(content).append("\r\n");
		return *this;
	}

	std::string parts_;
};

}
