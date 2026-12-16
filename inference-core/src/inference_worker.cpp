#include "kos/inference_worker.hpp"

#include "kos/framing.hpp"
#include "kos/inference.hpp"
#include "kos/protocol.hpp"

#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <thread>
#include <utility>

namespace kos {
namespace {

constexpr unsigned kSocketTimeoutSeconds = 5;

class Socket {
public:
    explicit Socket(int descriptor) : descriptor_(descriptor) {}
    ~Socket() {
        if (descriptor_ >= 0) {
            ::close(descriptor_);
        }
    }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    [[nodiscard]] int get() const noexcept {
        return descriptor_;
    }

private:
    int descriptor_;
};

nlohmann::json receive_required_frame(int socket_fd) {
    auto message = receive_frame(socket_fd);
    if (!message) {
        throw NetworkError("coordinator closed the connection");
    }
    return *message;
}

void validate_reply(const nlohmann::json& message,
                    const std::string& expected_type) {
    validate_envelope(message);
    const auto type = message["type"].get<std::string>();
    if (type == "error") {
        const auto reason =
            message.contains("message") && message["message"].is_string()
                ? message["message"].get<std::string>()
                : "coordinator rejected the request";
        throw ProtocolError(reason);
    }
    if (type != expected_type) {
        throw ProtocolError("unexpected coordinator response: " + type);
    }
}

void process_connection(const InferenceWorkerOptions& options,
                        const LinearModel& model,
                        std::stop_token stop_token) {
    Socket socket(connect_tcp(options.host, options.port));
    set_socket_timeouts(socket.get(), kSocketTimeoutSeconds);

    auto hello = make_message("hello", options.node_id);
    hello["role"] = "worker";
    hello["model_id"] = model.id;
    send_frame(socket.get(), hello);
    const auto hello_ack = receive_required_frame(socket.get());
    validate_reply(hello_ack, "hello_ack");
    if (!hello_ack.contains("peer_id") ||
        hello_ack["peer_id"] != options.node_id ||
        !hello_ack.contains("model_id") ||
        hello_ack["model_id"] != model.id) {
        throw ProtocolError("coordinator acknowledged the wrong worker");
    }
    std::cout << "worker " << options.node_id << " ready with model "
              << model.id << '\n';

    while (!stop_token.stop_requested()) {
        send_frame(socket.get(), make_message("request_task", options.node_id));
        const auto response = receive_required_frame(socket.get());
        validate_envelope(response);
        const auto type = response["type"].get<std::string>();
        if (type == "idle") {
            std::this_thread::sleep_for(options.poll_interval);
            continue;
        }
        if (type == "error") {
            validate_reply(response, "infer_task");
        }
        if (type != "infer_task") {
            throw ProtocolError("unexpected coordinator task response: " + type);
        }
        if (!response.contains("job_id") || !response["job_id"].is_string() ||
            !response.contains("item_index") ||
            !response["item_index"].is_number_unsigned() ||
            !response.contains("features") ||
            !response["features"].is_array()) {
            throw ProtocolError("coordinator sent a malformed inference task");
        }

        const auto job_id = response["job_id"].get<std::string>();
        const auto item_index =
            response["item_index"].get<std::uint64_t>();
        nlohmann::json result = make_message("task_result", options.node_id);
        result["job_id"] = job_id;
        result["item_index"] = item_index;
        try {
            std::vector<double> features;
            features.reserve(response["features"].size());
            for (const auto& feature : response["features"]) {
                if (!feature.is_number()) {
                    throw ProtocolError("inference features must be numeric");
                }
                features.push_back(feature.get<double>());
            }
            result["prediction"] = infer(model, features);
        } catch (const std::exception& error) {
            result["error"] = error.what();
        }

        send_frame(socket.get(), result);
        const auto ack = receive_required_frame(socket.get());
        validate_reply(ack, "task_result_ack");
        if (!ack.contains("job_id") || ack["job_id"] != job_id ||
            !ack.contains("item_index") ||
            !ack["item_index"].is_number_unsigned() ||
            ack["item_index"].get<std::uint64_t>() != item_index) {
            throw ProtocolError("coordinator acknowledged the wrong task");
        }
        std::cout << "worker " << options.node_id << " completed " << job_id
                  << " item " << item_index << '\n';
    }
}

}  // namespace

void run_inference_worker(const InferenceWorkerOptions& options,
                          std::stop_token stop_token) {
    if (options.host.empty() || !is_valid_node_id(options.node_id) ||
        options.poll_interval.count() <= 0 || options.model_path.empty()) {
        throw std::invalid_argument("worker host, identity, model, and interval must be valid");
    }
    const auto model = load_linear_model(options.model_path);

    auto retry_delay = std::chrono::milliseconds(100);
    constexpr auto max_retry_delay = std::chrono::milliseconds(2000);
    while (!stop_token.stop_requested()) {
        try {
            process_connection(options, model, stop_token);
            return;
        } catch (const ProtocolError&) {
            throw;
        } catch (const NetworkError& error) {
            if (stop_token.stop_requested()) {
                return;
            }
            std::cerr << "worker " << options.node_id << " disconnected: "
                      << error.what() << "; retrying in "
                      << retry_delay.count() << " ms\n";
            std::this_thread::sleep_for(retry_delay);
            retry_delay = std::min(retry_delay * 2, max_retry_delay);
        }
    }
}

}  // namespace kos
