#include "kos/framing.hpp"
#include "kos/node_client.hpp"
#include "kos/node_server.hpp"
#include "kos/protocol.hpp"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <exception>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

class SocketPair {
public:
    SocketPair() {
        int sockets[2]{};
        if (::socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) < 0) {
            throw std::runtime_error("socketpair failed");
        }
        first = sockets[0];
        second = sockets[1];
    }

    ~SocketPair() {
        if (first >= 0) {
            ::close(first);
        }
        if (second >= 0) {
            ::close(second);
        }
    }

    int first{-1};
    int second{-1};
};

class Socket {
public:
    explicit Socket(int value = -1) : descriptor(value) {}
    ~Socket() {
        if (descriptor >= 0) {
            ::close(descriptor);
        }
    }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Socket(Socket&& other) noexcept
        : descriptor(std::exchange(other.descriptor, -1)) {}
    Socket& operator=(Socket&&) = delete;

    int descriptor;
};

#define CHECK(condition)                                                     \
    do {                                                                      \
        if (!(condition)) {                                                   \
            throw std::runtime_error(std::string("check failed: ") +          \
                                     #condition + " at line " +               \
                                     std::to_string(__LINE__));                \
        }                                                                     \
    } while (false)

void write_bytes(int socket_fd,
                 const std::uint8_t* data,
                 std::size_t size) {
    std::size_t sent = 0;
    while (sent < size) {
        const auto result = ::send(socket_fd, data + sent, size - sent, 0);
        if (result <= 0) {
            throw std::runtime_error("test socket write failed");
        }
        sent += static_cast<std::size_t>(result);
    }
}

void perform_handshake(int socket_fd, const std::string& node_id) {
    kos::send_frame(socket_fd, kos::make_message("hello", node_id));
    const auto response = kos::receive_frame(socket_fd);
    CHECK(response.has_value());
    kos::validate_envelope(*response);
    CHECK((*response)["type"] == "hello_ack");
    CHECK((*response)["peer_id"] == node_id);
}

void test_framing_handles_partial_and_consecutive_messages() {
    SocketPair pair;
    const auto message = kos::make_message("hello", "partial-client");
    const auto body = message.dump();
    const auto length = static_cast<std::uint32_t>(body.size());
    const std::array<std::uint8_t, 4> header{
        static_cast<std::uint8_t>((length >> 24) & 0xff),
        static_cast<std::uint8_t>((length >> 16) & 0xff),
        static_cast<std::uint8_t>((length >> 8) & 0xff),
        static_cast<std::uint8_t>(length & 0xff),
    };

    write_bytes(pair.first, header.data(), 1);
    write_bytes(pair.first, header.data() + 1, header.size() - 1);
    write_bytes(pair.first,
                reinterpret_cast<const std::uint8_t*>(body.data()), 3);
    write_bytes(pair.first,
                reinterpret_cast<const std::uint8_t*>(body.data() + 3),
                body.size() - 3);
    kos::send_frame(pair.first, kos::make_message("heartbeat", "partial-client"));

    const auto first = kos::receive_frame(pair.second);
    const auto second = kos::receive_frame(pair.second);
    CHECK(first.has_value());
    CHECK(second.has_value());
    CHECK(*first == message);
    CHECK((*second)["type"] == "heartbeat");
}

void test_framing_rejects_oversized_and_truncated_frames() {
    {
        SocketPair pair;
        const std::array<std::uint8_t, 4> oversized{
            0, 1, 0, 1,
        };
        write_bytes(pair.first, oversized.data(), oversized.size());
        bool rejected = false;
        try {
            static_cast<void>(kos::receive_frame(pair.second));
        } catch (const kos::ProtocolError&) {
            rejected = true;
        }
        CHECK(rejected);
    }
    {
        SocketPair pair;
        const std::array<std::uint8_t, 2> partial_header{0, 0};
        write_bytes(pair.first, partial_header.data(), partial_header.size());
        ::shutdown(pair.first, SHUT_WR);

        bool rejected = false;
        try {
            static_cast<void>(kos::receive_frame(pair.second));
        } catch (const kos::NetworkError&) {
            rejected = true;
        }
        CHECK(rejected);
    }
}

void test_server_handles_multiple_clients_and_reconnects() {
    kos::NodeServer server("127.0.0.1", 0, "test-server");
    server.start();
    CHECK(server.port() != 0);

    std::vector<Socket> clients;
    clients.reserve(4);
    for (int index = 0; index < 4; ++index) {
        clients.emplace_back(kos::connect_tcp(
            "127.0.0.1", server.port()));
        perform_handshake(clients.back().descriptor,
                          "worker-" + std::to_string(index));
    }

    for (std::size_t index = 0; index < clients.size(); ++index) {
        auto heartbeat =
            kos::make_message("heartbeat", "worker-" + std::to_string(index));
        heartbeat["sequence"] = static_cast<std::uint64_t>(1);
        kos::send_frame(clients[index].descriptor, heartbeat);
        const auto response = kos::receive_frame(clients[index].descriptor);
        CHECK(response.has_value());
        CHECK((*response)["type"] == "heartbeat_ack");
        CHECK((*response)["sequence"] == 1);
    }

    ::close(clients.front().descriptor);
    clients.front().descriptor = -1;
    Socket reconnected(kos::connect_tcp("127.0.0.1", server.port()));
    perform_handshake(reconnected.descriptor, "worker-reconnected");
    auto heartbeat =
        kos::make_message("heartbeat", "worker-reconnected");
    heartbeat["sequence"] = static_cast<std::uint64_t>(2);
    kos::send_frame(reconnected.descriptor, heartbeat);
    const auto response = kos::receive_frame(reconnected.descriptor);
    CHECK(response.has_value());
    CHECK((*response)["sequence"] == 2);

    for (auto& client : clients) {
        if (client.descriptor >= 0) {
            ::close(client.descriptor);
            client.descriptor = -1;
        }
    }
    ::close(reconnected.descriptor);
    reconnected.descriptor = -1;
    server.stop();
}

void test_client_reconnects_after_server_restart() {
    kos::NodeServer first_server("127.0.0.1", 0, "test-server");
    first_server.start();
    const auto port = first_server.port();

    kos::NodeClientOptions options{
        .host = "127.0.0.1",
        .port = port,
        .node_id = "reconnecting-client",
        .heartbeat_count = 4,
        .heartbeat_interval = std::chrono::milliseconds(50),
    };
    std::exception_ptr client_error;
    std::thread client([&] {
        try {
            kos::run_node_client(options);
        } catch (...) {
            client_error = std::current_exception();
        }
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(130));
    first_server.stop();
    std::this_thread::sleep_for(std::chrono::milliseconds(250));

    kos::NodeServer restarted_server("127.0.0.1", port, "test-server");
    restarted_server.start();
    client.join();
    restarted_server.stop();

    if (client_error) {
        std::rethrow_exception(client_error);
    }
}

}  // namespace

int main() {
    const std::vector<std::pair<std::string, std::function<void()>>> tests{
        {"framing partial and consecutive messages",
         test_framing_handles_partial_and_consecutive_messages},
        {"framing rejects invalid frames",
         test_framing_rejects_oversized_and_truncated_frames},
        {"server multi-client and reconnect",
         test_server_handles_multiple_clients_and_reconnects},
        {"client reconnects after server restart",
         test_client_reconnects_after_server_restart},
    };

    int failures = 0;
    for (const auto& [name, test] : tests) {
        try {
            test();
            std::cout << "PASS " << name << '\n';
        } catch (const std::exception& error) {
            ++failures;
            std::cerr << "FAIL " << name << ": " << error.what() << '\n';
        }
    }
    return failures == 0 ? 0 : 1;
}
