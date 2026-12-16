#include "kos/inference_worker.hpp"
#include "kos/node_client.hpp"
#include "kos/node_server.hpp"

#include <charconv>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

namespace {

volatile std::sig_atomic_t stop_requested = 0;

void handle_signal(int) {
    stop_requested = 1;
}

std::uint16_t parse_port(std::string_view value) {
    unsigned int parsed = 0;
    const auto result =
        std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != value.data() + value.size() ||
        parsed == 0 || parsed > 65535) {
        throw std::invalid_argument("port must be between 1 and 65535");
    }
    return static_cast<std::uint16_t>(parsed);
}

std::uint64_t parse_count(std::string_view value) {
    std::uint64_t parsed = 0;
    const auto result =
        std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != value.data() + value.size() ||
        parsed == 0) {
        throw std::invalid_argument("heartbeat count must be a positive integer");
    }
    return parsed;
}

void print_usage(const char* executable) {
    std::cerr
        << "Usage:\n"
        << "  " << executable
        << " server <bind-address> <port> <node-id>\n"
        << "  " << executable
        << " client <host> <port> <node-id> [heartbeat-count]\n";
    std::cerr << "  " << executable
              << " worker <coordinator-host> <port> <node-id> <model-path>\n";
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 2) {
            print_usage(argv[0]);
            return 2;
        }

        const std::string_view command(argv[1]);
        if (command == "server" && argc == 5) {
            const auto port = parse_port(argv[3]);
            kos::NodeServer server(argv[2], port, argv[4]);
            server.start();
            std::signal(SIGINT, handle_signal);
            std::signal(SIGTERM, handle_signal);
            std::cout << "node server " << argv[4] << " listening on "
                      << argv[2] << ':' << server.port() << '\n';
            while (stop_requested == 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            server.stop();
            return 0;
        }

        if ((command == "client" && argc == 5) ||
            (command == "client" && argc == 6)) {
            kos::NodeClientOptions options{
                .host = argv[2],
                .port = parse_port(argv[3]),
                .node_id = argv[4],
                .heartbeat_count = std::nullopt,
                .heartbeat_interval = std::chrono::milliseconds(1000),
            };
            if (argc == 6) {
                options.heartbeat_count = parse_count(argv[5]);
            }
            kos::run_node_client(options);
            return 0;
        }

        if (command == "worker" && argc == 6) {
            kos::InferenceWorkerOptions options{
                .host = argv[2],
                .port = parse_port(argv[3]),
                .node_id = argv[4],
                .model_path = argv[5],
            };
            kos::run_inference_worker(options);
            return 0;
        }

        print_usage(argv[0]);
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
}
