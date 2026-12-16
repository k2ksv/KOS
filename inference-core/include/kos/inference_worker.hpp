#pragma once

#include <chrono>
#include <cstdint>
#include <stop_token>
#include <string>

namespace kos {

struct InferenceWorkerOptions {
    std::string host;
    std::uint16_t port;
    std::string node_id;
    std::string model_path;
    std::chrono::milliseconds poll_interval{50};
};

void run_inference_worker(const InferenceWorkerOptions& options,
                          std::stop_token stop_token = {});

}  // namespace kos
