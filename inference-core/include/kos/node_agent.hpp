#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <stop_token>
#include <string>

namespace kos {

struct NodeAgentOptions {
    std::string coordinator_address;
    std::string node_id;
    std::chrono::milliseconds heartbeat_interval{1000};
    std::optional<std::uint64_t> heartbeat_count;
};

void run_node_agent(const NodeAgentOptions& options,
                    std::stop_token stop_token = {});

}  // namespace kos
