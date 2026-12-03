#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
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

private:
    struct Worker {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> finished;
    };

    void accept_connections();
    void handle_client(int socket_fd) const;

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
};

}  // namespace kos
