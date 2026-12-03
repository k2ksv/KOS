#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>

#include "kos/protocol.hpp"

namespace kos {

class NetworkError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

void send_frame(int socket_fd, const nlohmann::json& message);
std::optional<nlohmann::json> receive_frame(int socket_fd);

int connect_tcp(const std::string& host, std::uint16_t port);
int create_tcp_listener(const std::string& bind_address,
                        std::uint16_t port,
                        std::uint16_t& bound_port);
void set_socket_timeouts(int socket_fd, unsigned timeout_seconds);

}  // namespace kos
