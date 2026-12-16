#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace kos {

class NodeServer {
public:
    NodeServer(std::string bind_address,
               std::uint16_t port,
               std::string node_id);
    ~NodeServer();

    NodeServer(const NodeServer&) = delete;
    NodeServer& operator=(const NodeServer&) = delete;

    void start();
    void stop();

    [[nodiscard]] std::uint16_t port() const noexcept;
    [[nodiscard]] nlohmann::json status() const;
    [[nodiscard]] nlohmann::json submit_inference_job(
        const std::string& model_id,
        std::vector<std::vector<double>> inputs);
    [[nodiscard]] nlohmann::json inference_job_status(
        const std::string& job_id) const;

private:
    enum class TaskState {
        pending,
        leased,
        completed,
        failed,
    };

    struct JobItem {
        std::vector<double> features;
        TaskState state{TaskState::pending};
        std::optional<double> prediction;
        std::string worker_id;
        std::string error;
    };

    struct InferenceJob {
        std::string id;
        std::string model_id;
        std::vector<JobItem> items;
    };

    struct WorkItem {
        std::string job_id;
        std::size_t item_index;
    };

    struct RegisteredWorker {
        std::string model_id;
        std::optional<WorkItem> active_task;
    };

    struct Worker {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> finished;
    };

    void accept_connections();
    void handle_client(int socket_fd);
    [[nodiscard]] nlohmann::json job_status_locked(
        const InferenceJob& job) const;
    [[nodiscard]] nlohmann::json worker_status_locked() const;
    [[nodiscard]] nlohmann::json take_task(const std::string& worker_id);
    void complete_task(const std::string& worker_id,
                       const nlohmann::json& message);
    void unregister_worker(const std::string& worker_id);

    std::string bind_address_;
    std::uint16_t requested_port_;
    std::uint16_t bound_port_{0};
    std::string node_id_;
    int listener_fd_{-1};
    std::atomic<bool> running_{false};
    std::thread accept_thread_;
    std::vector<Worker> workers_;
    std::mutex client_sockets_mutex_;
    std::vector<int> client_sockets_;
    mutable std::mutex coordinator_mutex_;
    std::deque<WorkItem> queued_tasks_;
    std::deque<std::string> worker_turns_;
    std::unordered_map<std::string, InferenceJob> jobs_;
    std::unordered_map<std::string, RegisteredWorker> registered_workers_;
    std::uint64_t next_job_id_{1};
};

}  // namespace kos
