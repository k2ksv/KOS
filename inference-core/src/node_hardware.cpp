#include "kos/node_hardware.hpp"

#include <sys/utsname.h>
#include <unistd.h>

#include <charconv>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace kos {
namespace {

std::string read_gpu_name_and_memory(std::uint64_t& vram_bytes) {
    constexpr std::string_view gpu_directory = "/proc/driver/nvidia/gpus";
    std::error_code error;
    std::filesystem::directory_iterator entry(gpu_directory, error);
    if (error) {
        return {};
    }

    const std::filesystem::directory_iterator end;
    if (entry == end) {
        return {};
    }

    std::ifstream information(entry->path() / "information");
    if (!information) {
        return {};
    }

    std::string gpu_name;
    std::string line;
    while (std::getline(information, line)) {
        constexpr std::string_view model_prefix = "Model:";
        constexpr std::string_view memory_prefix = "Video Memory:";
        if (line.starts_with(model_prefix)) {
            const auto first = line.find_first_not_of(" \t", model_prefix.size());
            if (first != std::string::npos) {
                gpu_name = line.substr(first);
            }
        } else if (line.starts_with(memory_prefix)) {
            const auto first = line.find_first_not_of(" \t", memory_prefix.size());
            if (first == std::string::npos) {
                continue;
            }
            const auto number_end = line.find_first_not_of("0123456789", first);
            if (number_end == first) {
                continue;
            }
            std::uint64_t amount = 0;
            const auto parsed =
                std::from_chars(line.data() + first, line.data() + number_end,
                                amount);
            if (parsed.ec != std::errc{}) {
                continue;
            }
            const auto unit_start = line.find_first_not_of(" \t", number_end);
            const std::string_view unit =
                unit_start == std::string::npos
                    ? std::string_view{}
                    : std::string_view(line).substr(unit_start);
            std::uint64_t multiplier = 0;
            if (unit.starts_with("MiB")) {
                multiplier = 1024ULL * 1024ULL;
            } else if (unit.starts_with("GiB")) {
                multiplier = 1024ULL * 1024ULL * 1024ULL;
            } else if (unit.starts_with("KiB")) {
                multiplier = 1024ULL;
            }
            if (multiplier != 0 &&
                amount <= std::numeric_limits<std::uint64_t>::max() /
                              multiplier) {
                vram_bytes = amount * multiplier;
            }
        }
    }
    return gpu_name;
}

}  // namespace

NodeHardware detect_node_hardware() {
    char hostname[256]{};
    if (::gethostname(hostname, sizeof(hostname)) != 0) {
        throw std::runtime_error("could not detect node hostname");
    }
    hostname[sizeof(hostname) - 1] = '\0';

    struct utsname operating_system {};
    if (::uname(&operating_system) != 0) {
        throw std::runtime_error("could not detect operating system");
    }

    const long cpu_cores = ::sysconf(_SC_NPROCESSORS_ONLN);
    const long memory_pages = ::sysconf(_SC_PHYS_PAGES);
    const long page_size = ::sysconf(_SC_PAGESIZE);
    if (cpu_cores <= 0 || memory_pages <= 0 || page_size <= 0 ||
        static_cast<unsigned long>(memory_pages) >
            std::numeric_limits<std::uint64_t>::max() /
                static_cast<unsigned long>(page_size)) {
        throw std::runtime_error("could not detect CPU or physical memory");
    }

    std::uint64_t gpu_vram_bytes = 0;
    auto gpu_name = read_gpu_name_and_memory(gpu_vram_bytes);
    return {
        .hostname = hostname,
        .os_name = std::string(operating_system.sysname) + " " +
                   operating_system.release,
        .cpu_cores = static_cast<std::uint32_t>(cpu_cores),
        .memory_bytes =
            static_cast<std::uint64_t>(memory_pages) *
            static_cast<std::uint64_t>(page_size),
        .gpu_name = std::move(gpu_name),
        .gpu_vram_bytes = gpu_vram_bytes,
    };
}

}  // namespace kos
