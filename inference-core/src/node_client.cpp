#include "kos/node_client.hpp"

#include "kos/framing.hpp"
#include "kos/protocol.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

#include <unistd.h>

namespace kos {
namespace {

constexpr unsigned kSocketTimeoutSeconds = 5;

std::optional<nlohmann::json> receive_required_frame(int socket_fd) {
    auto message = receive_frame(socket_fd);
    if (!message) {
        throw NetworkError("server closed the connection");
    }
    return message;
}

void validate_reply(const nlohmann::json& message,
                    const std::string& expected_type) {
    validate_envelope(message);
    const auto type = message["type"].get<std::string>();
    if (type == "error") {
        const auto reason =
            message.contains("message") && message["message"].is_string()
                ? message["message"].get<std::string>()
                : "server rejected the request";
        throw ProtocolError(reason);
    }
    if (type != expected_type) {
        throw ProtocolError("unexpected server response: " + type);
    }
}

}  // namespace

void run_node_client(const NodeClientOptions& options) {
    if (!is_valid_node_id(options.node_id)) {
        throw std::invalid_argument("node identity must be 1-64 safe characters");
    }
    if (options.host.empty() || options.heartbeat_interval.count() <= 0 ||
        (options.heartbeat_count && *options.heartbeat_count == 0)) {
        throw std::invalid_argument("client host, interval, and count must be valid");
    }

    std::uint64_t acknowledged = 0;
    auto retry_delay = std::chrono::milliseconds(100);
    constexpr auto max_retry_delay = std::chrono::milliseconds(2000);

    while (!options.heartbeat_count ||
           acknowledged < *options.heartbeat_count) {
        int socket_fd = -1;
        try {
            socket_fd = connect_tcp(options.host, options.port);
            set_socket_timeouts(socket_fd, kSocketTimeoutSeconds);

            send_frame(socket_fd, make_message("hello", options.node_id));
            const auto hello_ack = receive_required_frame(socket_fd);
            validate_reply(*hello_ack, "hello_ack");
            retry_delay = std::chrono::milliseconds(100);

            while (!options.heartbeat_count ||
                   acknowledged < *options.heartbeat_count) {
                std::this_thread::sleep_for(options.heartbeat_interval);
                if (acknowledged ==
                    std::numeric_limits<std::uint64_t>::max()) {
                    throw ProtocolError("heartbeat sequence is exhausted");
                }
                const auto sequence = acknowledged + 1;
                auto heartbeat = make_message("heartbeat", options.node_id);
                heartbeat["sequence"] = sequence;
                send_frame(socket_fd, heartbeat);

                const auto heartbeat_ack = receive_required_frame(socket_fd);
                validate_reply(*heartbeat_ack, "heartbeat_ack");
                if (!heartbeat_ack->contains("sequence") ||
                    !(*heartbeat_ack)["sequence"].is_number_unsigned() ||
                    (*heartbeat_ack)["sequence"].get<std::uint64_t>() !=
                        sequence) {
                    throw ProtocolError("server acknowledged the wrong heartbeat");
                }

                acknowledged = sequence;
                std::cout << "heartbeat acknowledged: " << acknowledged << '\n';
            }
            ::close(socket_fd);
        } catch (const ProtocolError&) {
            if (socket_fd >= 0) {
                ::close(socket_fd);
            }
            throw;
        } catch (const NetworkError& error) {
            if (socket_fd >= 0) {
                ::close(socket_fd);
            }
            std::cerr << "connection unavailable: " << error.what()
                      << "; retrying in " << retry_delay.count() << " ms\n";
            std::this_thread::sleep_for(retry_delay);
            retry_delay = std::min(retry_delay * 2, max_retry_delay);
        }
    }
}

}  // namespace kos
