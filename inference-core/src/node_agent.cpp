#include "kos/node_agent.hpp"

#include "kos/node_hardware.hpp"
#include "kos/protocol.hpp"
#include "node.grpc.pb.h"

#include <grpcpp/grpcpp.h>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <utility>

namespace kos {
namespace {

constexpr auto kRpcTimeout = std::chrono::seconds(5);
constexpr std::string_view kAgentVersion = "0.1.0";

void set_deadline(grpc::ClientContext& context) {
    context.set_deadline(std::chrono::system_clock::now() + kRpcTimeout);
}

bool is_retryable(const grpc::Status& status) {
    return status.error_code() == grpc::StatusCode::UNAVAILABLE ||
           status.error_code() == grpc::StatusCode::DEADLINE_EXCEEDED;
}

bool wait_before_retry(std::chrono::milliseconds delay,
                       std::stop_token stop_token) {
    constexpr auto sleep_step = std::chrono::milliseconds(100);
    auto remaining = delay;
    while (remaining > std::chrono::milliseconds::zero() &&
           !stop_token.stop_requested()) {
        const auto pause = std::min(remaining, sleep_step);
        std::this_thread::sleep_for(pause);
        remaining -= pause;
    }
    return !stop_token.stop_requested();
}

std::chrono::milliseconds next_retry_delay(
    std::chrono::milliseconds delay) {
    constexpr auto max_retry_delay = std::chrono::milliseconds(2000);
    return std::min(delay * 2, max_retry_delay);
}

void report_retry(const char* operation,
                  const grpc::Status& status,
                  std::chrono::milliseconds delay) {
    std::cerr << operation << " unavailable: " << status.error_message()
              << "; retrying in " << delay.count() << " ms\n";
}

[[noreturn]] void throw_rpc_error(const char* operation,
                                  const grpc::Status& status) {
    throw std::runtime_error(std::string(operation) + " failed (" +
                             std::to_string(
                                 static_cast<int>(status.error_code())) +
                             "): " +
                             status.error_message());
}

}  // namespace

void run_node_agent(const NodeAgentOptions& options,
                    std::stop_token stop_token) {
    if (options.coordinator_address.empty() ||
        !is_valid_node_id(options.node_id) ||
        options.heartbeat_interval.count() <= 0 ||
        (options.heartbeat_count && *options.heartbeat_count == 0)) {
        throw std::invalid_argument("node agent configuration is invalid");
    }

    const auto hardware = detect_node_hardware();
    auto channel = grpc::CreateChannel(options.coordinator_address,
                                        grpc::InsecureChannelCredentials());
    auto stub = kos::node::v1::NodeRegistry::NewStub(std::move(channel));

    kos::node::v1::RegisterNodeRequest registration;
    registration.set_node_id(options.node_id);
    registration.set_hostname(hardware.hostname);
    registration.set_os_name(hardware.os_name);
    registration.set_agent_version(kAgentVersion.data(),
                                   kAgentVersion.size());
    registration.set_cpu_cores(hardware.cpu_cores);
    registration.set_memory_bytes(hardware.memory_bytes);
    registration.set_gpu_name(hardware.gpu_name);
    registration.set_gpu_vram_bytes(hardware.gpu_vram_bytes);

    kos::node::v1::RegisterNodeResponse registration_response;
    auto retry_delay = std::chrono::milliseconds(100);
    while (!stop_token.stop_requested()) {
        grpc::ClientContext registration_context;
        set_deadline(registration_context);
        const auto registration_status =
            stub->RegisterNode(&registration_context, registration,
                               &registration_response);
        if (registration_status.ok()) {
            break;
        }
        if (!is_retryable(registration_status)) {
            throw_rpc_error("node registration", registration_status);
        }
        report_retry("node registration", registration_status, retry_delay);
        if (!wait_before_retry(retry_delay, stop_token)) {
            return;
        }
        retry_delay = next_retry_delay(retry_delay);
    }
    if (stop_token.stop_requested()) {
        return;
    }
    std::cout << "registered node " << registration_response.node_id()
              << " as " << registration_response.status() << '\n';

    std::uint64_t sequence = 0;
    retry_delay = std::chrono::milliseconds(100);
    while (!stop_token.stop_requested() &&
           (!options.heartbeat_count ||
            sequence < *options.heartbeat_count)) {
        auto remaining = options.heartbeat_interval;
        constexpr auto sleep_step = std::chrono::milliseconds(100);
        while (remaining > std::chrono::milliseconds::zero() &&
               !stop_token.stop_requested()) {
            const auto pause = std::min(remaining, sleep_step);
            std::this_thread::sleep_for(pause);
            remaining -= pause;
        }
        if (stop_token.stop_requested()) {
            break;
        }
        if (sequence == std::numeric_limits<std::uint64_t>::max()) {
            throw std::overflow_error("heartbeat sequence is exhausted");
        }

        kos::node::v1::HeartbeatRequest heartbeat;
        heartbeat.set_node_id(options.node_id);
        heartbeat.set_sequence(sequence + 1);
        heartbeat.set_available(true);
        bool heartbeat_acknowledged = false;
        while (!stop_token.stop_requested()) {
            kos::node::v1::HeartbeatResponse heartbeat_response;
            grpc::ClientContext heartbeat_context;
            set_deadline(heartbeat_context);
            const auto heartbeat_status = stub->Heartbeat(
                &heartbeat_context, heartbeat, &heartbeat_response);
            if (heartbeat_status.ok()) {
                sequence = heartbeat.sequence();
                heartbeat_acknowledged = true;
                std::cout << "heartbeat " << sequence
                          << " acknowledged: " << heartbeat_response.status()
                          << '\n';
                retry_delay = std::chrono::milliseconds(100);
                break;
            }
            if (!is_retryable(heartbeat_status)) {
                throw_rpc_error("node heartbeat", heartbeat_status);
            }
            report_retry("node heartbeat", heartbeat_status, retry_delay);
            if (!wait_before_retry(retry_delay, stop_token)) {
                break;
            }
            retry_delay = next_retry_delay(retry_delay);
        }
        if (!heartbeat_acknowledged) {
            break;
        }
    }
}

}  // namespace kos
