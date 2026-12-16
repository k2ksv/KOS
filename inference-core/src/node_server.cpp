#include "kos/node_server.hpp"

#include "kos/framing.hpp"
#include "kos/protocol.hpp"

#include <cerrno>
#include <cstring>
#include <iostream>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace kos {
namespace {

constexpr std::size_t kMaxConcurrentClients = 64;
constexpr unsigned kSocketTimeoutSeconds = 5;

std::uint64_t read_sequence(const nlohmann::json& message) {
    if (!message.contains("sequence") ||
        !message["sequence"].is_number_unsigned() ||
        message["sequence"].get<std::uint64_t>() == 0) {
        throw ProtocolError("heartbeat has an invalid sequence number");
    }
    return message["sequence"].get<std::uint64_t>();
}

void send_error(int socket_fd,
                const std::string& server_id,
                const std::string& reason) {
    auto response = make_message("error", server_id);
    response["message"] = reason;
    send_frame(socket_fd, response);
}

}  // namespace

NodeServer::NodeServer(std::string bind_address,
                       std::uint16_t port,
                       std::string node_id)
    : bind_address_(std::move(bind_address)),
      requested_port_(port),
      node_id_(std::move(node_id)) {
    if (!is_valid_node_id(node_id_)) {
        throw std::invalid_argument("node identity must be 1-64 safe characters");
    }
}

NodeServer::~NodeServer() {
    stop();
}

void NodeServer::start() {
    if (running_.load()) {
        throw std::logic_error("node server is already running");
    }
    if (listener_fd_ >= 0) {
        throw std::logic_error("node server must be stopped before it restarts");
    }

    workers_.reserve(kMaxConcurrentClients);
    client_sockets_.reserve(kMaxConcurrentClients);
    listener_fd_ =
        create_tcp_listener(bind_address_, requested_port_, bound_port_);
    running_.store(true);
    try {
        accept_thread_ = std::thread(&NodeServer::accept_connections, this);
    } catch (...) {
        running_.store(false);
        ::close(listener_fd_);
        listener_fd_ = -1;
        throw;
    }
}

void NodeServer::stop() {
    running_.store(false);
    if (accept_thread_.joinable()) {
        accept_thread_.join();
    }

    {
        std::lock_guard lock(client_sockets_mutex_);
        for (const int client_socket : client_sockets_) {
            ::shutdown(client_socket, SHUT_RDWR);
        }
    }

    for (auto& worker : workers_) {
        if (worker.thread.joinable()) {
            worker.thread.join();
        }
    }
    workers_.clear();

    if (listener_fd_ >= 0) {
        ::close(listener_fd_);
        listener_fd_ = -1;
    }
}

std::uint16_t NodeServer::port() const noexcept {
    return bound_port_;
}

nlohmann::json NodeServer::status() const {
    std::lock_guard lock(coordinator_mutex_);
    return {
        {"status", running_.load() ? "online" : "stopped"},
        {"tcp_port", bound_port_},
        {"worker_count", registered_workers_.size()},
        {"workers", worker_status_locked()},
        {"queued_tasks", queued_tasks_.size()},
        {"job_count", jobs_.size()},
    };
}

nlohmann::json NodeServer::submit_inference_job(
    const std::string& model_id,
    std::vector<std::vector<double>> inputs) {
    if (!is_valid_node_id(model_id)) {
        throw std::invalid_argument("model ID is invalid");
    }
    if (inputs.empty() || inputs.size() > 64) {
        throw std::invalid_argument("a job must contain 1-64 input rows");
    }
    for (const auto& features : inputs) {
        if (features.empty() || features.size() > 64) {
            throw std::invalid_argument("each input row must contain 1-64 features");
        }
        for (const double feature : features) {
            if (!std::isfinite(feature)) {
                throw std::invalid_argument("input features must be finite");
            }
        }
    }

    std::lock_guard lock(coordinator_mutex_);
    if (next_job_id_ == std::numeric_limits<std::uint64_t>::max()) {
        throw std::overflow_error("job ID sequence is exhausted");
    }
    InferenceJob job{
        .id = "job-" + std::to_string(next_job_id_++),
        .model_id = model_id,
        .items = {},
    };
    job.items.reserve(inputs.size());
    for (auto& features : inputs) {
        job.items.push_back({
            .features = std::move(features),
            .state = TaskState::pending,
            .prediction = std::nullopt,
            .worker_id = {},
            .error = {},
        });
    }
    const auto job_id = job.id;
    for (std::size_t index = 0; index < job.items.size(); ++index) {
        queued_tasks_.push_back({.job_id = job_id, .item_index = index});
    }
    auto [iterator, inserted] = jobs_.emplace(job_id, std::move(job));
    if (!inserted) {
        throw std::logic_error("generated duplicate job ID");
    }
    return job_status_locked(iterator->second);
}

nlohmann::json NodeServer::inference_job_status(
    const std::string& job_id) const {
    std::lock_guard lock(coordinator_mutex_);
    const auto job = jobs_.find(job_id);
    if (job == jobs_.end()) {
        throw std::out_of_range("inference job was not found");
    }
    return job_status_locked(job->second);
}

nlohmann::json NodeServer::job_status_locked(const InferenceJob& job) const {
    std::size_t finished = 0;
    bool has_failed_items = false;
    bool has_leased_items = false;
    nlohmann::json items = nlohmann::json::array();
    for (std::size_t index = 0; index < job.items.size(); ++index) {
        const auto& item = job.items[index];
        std::string state;
        switch (item.state) {
            case TaskState::pending:
                state = "queued";
                break;
            case TaskState::leased:
                state = "running";
                has_leased_items = true;
                break;
            case TaskState::completed:
                state = "completed";
                ++finished;
                break;
            case TaskState::failed:
                state = "failed";
                ++finished;
                has_failed_items = true;
                break;
        }
        nlohmann::json result{
            {"index", index},
            {"status", state},
            {"features", item.features},
            {"worker_id", item.worker_id},
        };
        if (item.prediction) {
            result["prediction"] = *item.prediction;
        }
        if (!item.error.empty()) {
            result["error"] = item.error;
        }
        items.push_back(std::move(result));
    }

    std::string status_name = "queued";
    if (finished == job.items.size()) {
        status_name = has_failed_items ? "failed" : "completed";
    } else if (finished > 0 || has_leased_items) {
        status_name = "running";
    }
    return {
        {"job_id", job.id},
        {"model_id", job.model_id},
        {"status", status_name},
        {"total", job.items.size()},
        {"finished", finished},
        {"items", std::move(items)},
    };
}

nlohmann::json NodeServer::worker_status_locked() const {
    nlohmann::json workers = nlohmann::json::array();
    for (const auto& [worker_id, worker] : registered_workers_) {
        nlohmann::json entry{
            {"node_id", worker_id},
            {"model_id", worker.model_id},
            {"status", worker.active_task ? "busy" : "idle"},
        };
        if (worker.active_task) {
            entry["job_id"] = worker.active_task->job_id;
            entry["item_index"] = worker.active_task->item_index;
        }
        workers.push_back(std::move(entry));
    }
    return workers;
}

nlohmann::json NodeServer::take_task(const std::string& worker_id) {
    std::lock_guard lock(coordinator_mutex_);
    const auto worker = registered_workers_.find(worker_id);
    if (worker == registered_workers_.end()) {
        throw ProtocolError("worker is not registered");
    }
    if (worker->second.active_task) {
        throw ProtocolError("worker requested a task while already busy");
    }

    if (queued_tasks_.empty() || worker_turns_.empty() ||
        worker_turns_.front() != worker_id) {
        auto idle = make_message("idle", node_id_);
        return idle;
    }

    worker_turns_.pop_front();
    worker_turns_.push_back(worker_id);
    for (auto task_iterator = queued_tasks_.begin();
         task_iterator != queued_tasks_.end(); ++task_iterator) {
        const auto job = jobs_.find(task_iterator->job_id);
        if (job == jobs_.end() ||
            task_iterator->item_index >= job->second.items.size() ||
            job->second.items[task_iterator->item_index].state !=
                TaskState::pending ||
            job->second.model_id != worker->second.model_id) {
            continue;
        }

        const auto task = *task_iterator;
        queued_tasks_.erase(task_iterator);
        auto& item = job->second.items[task.item_index];
        item.state = TaskState::leased;
        item.worker_id = worker_id;
        worker->second.active_task = task;

        auto response = make_message("infer_task", node_id_);
        response["job_id"] = task.job_id;
        response["item_index"] = task.item_index;
        response["features"] = item.features;
        return response;
    }
    return make_message("idle", node_id_);
}

void NodeServer::complete_task(const std::string& worker_id,
                               const nlohmann::json& message) {
    if (!message.contains("job_id") || !message["job_id"].is_string() ||
        !message.contains("item_index") ||
        !message["item_index"].is_number_unsigned()) {
        throw ProtocolError("task result is missing its task identity");
    }
    const auto job_id = message["job_id"].get<std::string>();
    const auto item_index = message["item_index"].get<std::size_t>();
    const bool has_prediction = message.contains("prediction") &&
                                message["prediction"].is_number();
    const bool has_error =
        message.contains("error") && message["error"].is_string();
    if (has_prediction == has_error) {
        throw ProtocolError("task result must contain a prediction or error");
    }

    const auto prediction =
        has_prediction ? message["prediction"].get<double>() : 0.0;
    if (has_prediction && !std::isfinite(prediction)) {
        throw ProtocolError("task prediction must be finite");
    }
    const auto error =
        has_error ? message["error"].get<std::string>() : std::string{};

    std::lock_guard lock(coordinator_mutex_);
    const auto worker = registered_workers_.find(worker_id);
    if (worker == registered_workers_.end() || !worker->second.active_task ||
        worker->second.active_task->job_id != job_id ||
        worker->second.active_task->item_index != item_index) {
        throw ProtocolError("task result does not match the worker's active task");
    }
    const auto job = jobs_.find(job_id);
    if (job == jobs_.end() || item_index >= job->second.items.size()) {
        throw ProtocolError("task result references an unknown task");
    }
    auto& item = job->second.items[item_index];
    if (item.state != TaskState::leased || item.worker_id != worker_id) {
        throw ProtocolError("task is no longer leased to this worker");
    }

    if (has_prediction) {
        item.prediction = prediction;
        item.state = TaskState::completed;
    } else {
        item.error = error.empty() ? "worker inference failed" : error;
        item.state = TaskState::failed;
    }
    worker->second.active_task.reset();
}

void NodeServer::unregister_worker(const std::string& worker_id) {
    std::lock_guard lock(coordinator_mutex_);
    const auto worker = registered_workers_.find(worker_id);
    if (worker == registered_workers_.end()) {
        return;
    }
    if (worker->second.active_task) {
        const auto task = *worker->second.active_task;
        const auto job = jobs_.find(task.job_id);
        if (job != jobs_.end() && task.item_index < job->second.items.size()) {
            auto& item = job->second.items[task.item_index];
            if (item.state == TaskState::leased &&
                item.worker_id == worker_id) {
                item.state = TaskState::pending;
                item.worker_id.clear();
                queued_tasks_.push_front(task);
            }
        }
    }
    registered_workers_.erase(worker);
    worker_turns_.erase(
        std::remove(worker_turns_.begin(), worker_turns_.end(), worker_id),
        worker_turns_.end());
}

void NodeServer::accept_connections() {
    while (running_.load()) {
        workers_.erase(
            std::remove_if(workers_.begin(), workers_.end(),
                           [](Worker& worker) {
                               if (!worker.finished->load()) {
                                   return false;
                               }
                               if (worker.thread.joinable()) {
                                   worker.thread.join();
                               }
                               return true;
                           }),
            workers_.end());

        pollfd event{listener_fd_, POLLIN, 0};
        const int poll_result = ::poll(&event, 1, 200);
        if (poll_result == 0) {
            continue;
        }
        if (poll_result < 0) {
            if (errno == EINTR) {
                continue;
            }
            std::cerr << "accept poll failed: " << std::strerror(errno) << '\n';
            break;
        }
        if ((event.revents & POLLIN) == 0) {
            continue;
        }

        const int client_socket =
            ::accept(listener_fd_, nullptr, nullptr);
        if (client_socket < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            if (running_.load()) {
                std::cerr << "accept failed: " << std::strerror(errno) << '\n';
            }
            break;
        }

        if (workers_.size() >= kMaxConcurrentClients) {
            ::close(client_socket);
            continue;
        }

        {
            std::lock_guard lock(client_sockets_mutex_);
            client_sockets_.push_back(client_socket);
        }
        auto finished = std::make_shared<std::atomic<bool>>(false);
        std::thread worker;
        try {
            worker = std::thread([this, client_socket, finished] {
                try {
                    handle_client(client_socket);
                } catch (const std::exception& error) {
                    std::cerr << "client connection failed: " << error.what()
                              << '\n';
                }
                {
                    std::lock_guard lock(client_sockets_mutex_);
                    ::close(client_socket);
                    client_sockets_.erase(
                        std::remove(client_sockets_.begin(),
                                    client_sockets_.end(), client_socket),
                        client_sockets_.end());
                }
                finished->store(true);
            });
        } catch (const std::system_error& error) {
            {
                std::lock_guard lock(client_sockets_mutex_);
                ::close(client_socket);
                client_sockets_.erase(
                    std::remove(client_sockets_.begin(),
                                client_sockets_.end(), client_socket),
                    client_sockets_.end());
            }
            std::cerr << "could not start client worker: " << error.what()
                      << '\n';
            continue;
        }
        workers_.push_back({std::move(worker), std::move(finished)});
    }
    running_.store(false);
}

void NodeServer::handle_client(int socket_fd) {
    set_socket_timeouts(socket_fd, kSocketTimeoutSeconds);

    const auto hello = receive_frame(socket_fd);
    if (!hello) {
        return;
    }
    validate_envelope(*hello);
    if ((*hello)["type"].get<std::string>() != "hello") {
        send_error(socket_fd, node_id_, "expected hello message");
        return;
    }

    const std::string peer_id = (*hello)["node_id"].get<std::string>();
    bool is_worker = false;
    if (hello->contains("role")) {
        if (!(*hello)["role"].is_string() ||
            (*hello)["role"].get<std::string>() != "worker" ||
            !hello->contains("model_id") ||
            !(*hello)["model_id"].is_string() ||
            !is_valid_node_id((*hello)["model_id"].get<std::string>())) {
            send_error(socket_fd, node_id_, "invalid worker registration");
            return;
        }
        const auto model_id = (*hello)["model_id"].get<std::string>();
        {
            std::lock_guard lock(coordinator_mutex_);
            if (registered_workers_.contains(peer_id)) {
                send_error(socket_fd, node_id_, "worker ID is already connected");
                return;
            }
            registered_workers_.emplace(
                peer_id,
                RegisteredWorker{.model_id = model_id, .active_task = std::nullopt});
            worker_turns_.push_back(peer_id);
        }
        is_worker = true;
    }

    auto hello_ack = make_message("hello_ack", node_id_);
    hello_ack["peer_id"] = peer_id;
    if (is_worker) {
        hello_ack["model_id"] =
            (*hello)["model_id"].get<std::string>();
    }
    try {
        send_frame(socket_fd, hello_ack);
        std::cout << (is_worker ? "worker connected: " : "node connected: ")
                  << peer_id << '\n';
        while (true) {
            const auto message = receive_frame(socket_fd);
            if (!message) {
                break;
            }
            validate_envelope(*message);

            if ((*message)["node_id"].get<std::string>() != peer_id) {
                send_error(socket_fd, node_id_, "node identity changed in session");
                break;
            }
            const auto type = (*message)["type"].get<std::string>();
            if (type == "heartbeat") {
                auto heartbeat_ack = make_message("heartbeat_ack", node_id_);
                heartbeat_ack["sequence"] = read_sequence(*message);
                send_frame(socket_fd, heartbeat_ack);
            } else if (is_worker && type == "request_task") {
                send_frame(socket_fd, take_task(peer_id));
            } else if (is_worker && type == "task_result") {
                complete_task(peer_id, *message);
                auto result_ack = make_message("task_result_ack", node_id_);
                result_ack["job_id"] = (*message)["job_id"];
                result_ack["item_index"] = (*message)["item_index"];
                send_frame(socket_fd, result_ack);
            } else {
                send_error(socket_fd, node_id_, "unsupported message type");
                break;
            }
        }
    } catch (...) {
        if (is_worker) {
            unregister_worker(peer_id);
        }
        throw;
    }
    if (is_worker) {
        unregister_worker(peer_id);
    }
}

}  // namespace kos
