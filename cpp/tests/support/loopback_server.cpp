#include "support/loopback_server.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <stdexcept>
#include <utility>

#include "portus/http_message.hpp"
#include "portus/socket.hpp"

namespace aedilis::testing {

namespace {

constexpr int kConnectTimeoutMs = 3000;
constexpr int kWaitMs = 100;
constexpr std::chrono::seconds kExchangeTimeout{10};
constexpr std::size_t kMaxHeadBytes = 64 * 1024;

// Closes the socket when the exchange ends, also by exception.
class Connection {
public:
	explicit Connection(int port) : socket_(portus::connect_tcp("127.0.0.1", port, kConnectTimeoutMs)) {}
	~Connection() { portus::close_socket(socket_); }
	Connection(const Connection&) = delete;
	Connection& operator=(const Connection&) = delete;

	void send(std::string_view data, std::chrono::steady_clock::time_point deadline) const {
		while (!data.empty() && std::chrono::steady_clock::now() < deadline) {
			const long sent = portus::socket_send(socket_, data.data(), data.size());
			if (sent > 0) {
				data.remove_prefix(static_cast<std::size_t>(sent));
			} else if (portus::last_error_would_block()) {
				portus::wait_socket(socket_, portus::kWrite, kWaitMs);
			} else {
				return;	// the server may answer and close before it has read everything
			}
		}
	}

	[[nodiscard]] std::string receive_all(std::chrono::steady_clock::time_point deadline) const {
		std::string received;
		std::array<char, 4096> buffer{};
		while (std::chrono::steady_clock::now() < deadline) {
			const long count = portus::socket_recv(socket_, buffer.data(), buffer.size());
			if (count > 0) {
				received.append(buffer.data(), static_cast<std::size_t>(count));
			} else if (count < 0 && portus::last_error_would_block()) {
				portus::wait_socket(socket_, portus::kRead, kWaitMs);
			} else {
				break;
			}
		}
		return received;
	}

private:
	portus::socket_t socket_;
};

}

LoopbackServer::LoopbackServer(portus::HttpServerOptions options)
	: server_(loop_.loop(), std::move(options)), port_(server_.listen(0, "127.0.0.1")) {}

LoopbackServer::~LoopbackServer() {
	server_.close();
}

HttpAnswer LoopbackServer::request(std::string_view method, std::string_view target,
	std::string_view extra_headers, std::string_view body) const {
	std::string message(method);
	message += ' ';
	message += target;
	message += " HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n";
	message += extra_headers;
	message += "\r\n";
	message += body;

	const auto deadline = std::chrono::steady_clock::now() + kExchangeTimeout;
	const Connection connection(port_);
	connection.send(message, deadline);
	const std::string received = connection.receive_all(deadline);

	portus::ResponseHead head;
	std::size_t consumed = 0;
	if (portus::parse_response_head(received, kMaxHeadBytes, head, consumed) != portus::ParseResult::Ok) {
		throw std::runtime_error("no complete HTTP response head");
	}
	return {head.status, std::move(head.headers), received.substr(consumed)};
}

}
