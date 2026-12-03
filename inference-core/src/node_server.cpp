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

void NodeServer::handle_client(int socket_fd) const {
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
    auto hello_ack = make_message("hello_ack", node_id_);
    hello_ack["peer_id"] = peer_id;
    send_frame(socket_fd, hello_ack);
    std::cout << "node connected: " << peer_id << '\n';

    while (true) {
        const auto message = receive_frame(socket_fd);
        if (!message) {
            return;
        }
        validate_envelope(*message);

        if ((*message)["node_id"].get<std::string>() != peer_id) {
            send_error(socket_fd, node_id_, "node identity changed in session");
            return;
        }
        if ((*message)["type"].get<std::string>() != "heartbeat") {
            send_error(socket_fd, node_id_, "unsupported message type");
            return;
        }

        auto heartbeat_ack = make_message("heartbeat_ack", node_id_);
        heartbeat_ack["sequence"] = read_sequence(*message);
        send_frame(socket_fd, heartbeat_ack);
    }
}

}  // namespace kos
