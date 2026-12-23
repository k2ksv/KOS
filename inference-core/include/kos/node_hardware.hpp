#pragma once

#include <cstdint>
#include <string>

namespace kos {

struct NodeHardware {
    std::string hostname;
    std::string os_name;
    std::uint32_t cpu_cores;
    std::uint64_t memory_bytes;
    std::string gpu_name;
    std::uint64_t gpu_vram_bytes;
};

[[nodiscard]] NodeHardware detect_node_hardware();

}  // namespace kos
