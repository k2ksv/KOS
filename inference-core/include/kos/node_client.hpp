#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

namespace kos {

struct NodeClientOptions {
    std::string host;
    std::uint16_t port;
    std::string node_id;
    std::optional<std::uint64_t> heartbeat_count;
    std::chrono::milliseconds heartbeat_interval{1000};
};

void run_node_client(const NodeClientOptions& options);

}  // namespace kos
