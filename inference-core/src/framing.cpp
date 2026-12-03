#include "kos/framing.hpp"

#include <array>
#include <cerrno>
#include <cstring>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <string_view>
#include <vector>

namespace kos {
namespace {

void send_all(int socket_fd, const std::uint8_t* data, std::size_t size) {
    std::size_t sent = 0;
    while (sent < size) {
        const auto result =
            ::send(socket_fd, data + sent, size - sent, MSG_NOSIGNAL);
        if (result > 0) {
            sent += static_cast<std::size_t>(result);
            continue;
        }
        if (result == 0) {
            throw NetworkError("peer closed the connection during write");
        }
        if (result < 0 && errno == EINTR) {
            continue;
        }
        throw NetworkError("socket write failed: " +
                           std::string(std::strerror(errno)));
    }
}

bool receive_exact(int socket_fd,
                   std::uint8_t* data,
                   std::size_t size,
                   bool allow_clean_eof) {
    std::size_t received = 0;
    while (received < size) {
        const auto result =
            ::recv(socket_fd, data + received, size - received, 0);
        if (result > 0) {
            received += static_cast<std::size_t>(result);
            continue;
        }
        if (result == 0) {
            if (received == 0 && allow_clean_eof) {
                return false;
            }
            throw NetworkError("peer closed the connection mid-frame");
        }
        if (errno == EINTR) {
            continue;
        }
        throw NetworkError("socket read failed: " +
                           std::string(std::strerror(errno)));
    }
    return true;
}

std::string socket_error(std::string_view action, int error) {
    return std::string(action) + ": " + std::strerror(error);
}

}  // namespace

void send_frame(int socket_fd, const nlohmann::json& message) {
    std::string body;
    try {
        body = message.dump();
    } catch (const nlohmann::json::exception& error) {
        throw ProtocolError(std::string("could not encode message: ") +
                            error.what());
    }

    if (body.empty() || body.size() > kMaxFrameSize) {
        throw ProtocolError("message frame size is outside the allowed range");
    }

    const auto length = static_cast<std::uint32_t>(body.size());
    const std::array<std::uint8_t, 4> header{
        static_cast<std::uint8_t>((length >> 24) & 0xff),
        static_cast<std::uint8_t>((length >> 16) & 0xff),
        static_cast<std::uint8_t>((length >> 8) & 0xff),
        static_cast<std::uint8_t>(length & 0xff),
    };

    send_all(socket_fd, header.data(), header.size());
    send_all(socket_fd,
             reinterpret_cast<const std::uint8_t*>(body.data()),
             body.size());
}

std::optional<nlohmann::json> receive_frame(int socket_fd) {
    std::array<std::uint8_t, 4> header{};
    if (!receive_exact(socket_fd, header.data(), header.size(), true)) {
        return std::nullopt;
    }

    const auto length =
        (static_cast<std::uint32_t>(header[0]) << 24) |
        (static_cast<std::uint32_t>(header[1]) << 16) |
        (static_cast<std::uint32_t>(header[2]) << 8) |
        static_cast<std::uint32_t>(header[3]);
    if (length == 0 || length > kMaxFrameSize) {
        throw ProtocolError("incoming frame size is outside the allowed range");
    }

    std::string body(length, '\0');
    receive_exact(socket_fd,
                  reinterpret_cast<std::uint8_t*>(body.data()),
                  body.size(),
                  false);

    try {
        return nlohmann::json::parse(body);
    } catch (const nlohmann::json::exception& error) {
        throw ProtocolError(std::string("incoming frame is not valid JSON: ") +
                            error.what());
    }
}

int connect_tcp(const std::string& host, std::uint16_t port) {
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    addrinfo* addresses = nullptr;
    const auto service = std::to_string(port);
    const int lookup_result =
        ::getaddrinfo(host.c_str(), service.c_str(), &hints, &addresses);
    if (lookup_result != 0) {
        throw NetworkError("could not resolve " + host + ": " +
                           ::gai_strerror(lookup_result));
    }

    int connected_socket = -1;
    int last_error = ECONNREFUSED;
    for (const auto* address = addresses; address != nullptr;
         address = address->ai_next) {
        const int socket_fd =
            ::socket(address->ai_family, address->ai_socktype,
                     address->ai_protocol);
        if (socket_fd < 0) {
            last_error = errno;
            continue;
        }
        if (::connect(socket_fd, address->ai_addr, address->ai_addrlen) == 0) {
            connected_socket = socket_fd;
            break;
        }
        last_error = errno;
        ::close(socket_fd);
    }
    ::freeaddrinfo(addresses);

    if (connected_socket < 0) {
        throw NetworkError(socket_error("could not connect to " + host, last_error));
    }
    return connected_socket;
}

int create_tcp_listener(const std::string& bind_address,
                        std::uint16_t port,
                        std::uint16_t& bound_port) {
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    hints.ai_flags = AI_PASSIVE;

    addrinfo* addresses = nullptr;
    const auto service = std::to_string(port);
    const int lookup_result = ::getaddrinfo(
        bind_address.c_str(), service.c_str(), &hints, &addresses);
    if (lookup_result != 0) {
        throw NetworkError("could not resolve bind address " + bind_address +
                           ": " + ::gai_strerror(lookup_result));
    }

    int listener = -1;
    int last_error = EADDRNOTAVAIL;
    for (const auto* address = addresses; address != nullptr;
         address = address->ai_next) {
        const int socket_fd =
            ::socket(address->ai_family, address->ai_socktype,
                     address->ai_protocol);
        if (socket_fd < 0) {
            last_error = errno;
            continue;
        }

        const int reuse_address = 1;
        ::setsockopt(socket_fd, SOL_SOCKET, SO_REUSEADDR, &reuse_address,
                     sizeof(reuse_address));
        if (::bind(socket_fd, address->ai_addr, address->ai_addrlen) == 0 &&
            ::listen(socket_fd, SOMAXCONN) == 0) {
            listener = socket_fd;
            break;
        }
        last_error = errno;
        ::close(socket_fd);
    }
    ::freeaddrinfo(addresses);

    if (listener < 0) {
        throw NetworkError(socket_error("could not listen on " + bind_address,
                                        last_error));
    }

    sockaddr_storage address{};
    socklen_t address_size = sizeof(address);
    if (::getsockname(listener, reinterpret_cast<sockaddr*>(&address),
                      &address_size) < 0) {
        const int error = errno;
        ::close(listener);
        throw NetworkError(socket_error("could not inspect listening socket",
                                        error));
    }
    if (address.ss_family == AF_INET) {
        bound_port =
            ntohs(reinterpret_cast<const sockaddr_in*>(&address)->sin_port);
    } else if (address.ss_family == AF_INET6) {
        bound_port =
            ntohs(reinterpret_cast<const sockaddr_in6*>(&address)->sin6_port);
    } else {
        ::close(listener);
        throw NetworkError("listening socket has an unsupported address family");
    }

    return listener;
}

void set_socket_timeouts(int socket_fd, unsigned timeout_seconds) {
    const timeval timeout{
        static_cast<time_t>(timeout_seconds),
        0,
    };
    if (::setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout,
                     sizeof(timeout)) < 0 ||
        ::setsockopt(socket_fd, SOL_SOCKET, SO_SNDTIMEO, &timeout,
                     sizeof(timeout)) < 0) {
        throw NetworkError(socket_error("could not configure socket timeout",
                                        errno));
    }
}

}  // namespace kos
