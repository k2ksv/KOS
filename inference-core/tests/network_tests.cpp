#include "kos/framing.hpp"
#include "kos/inference.hpp"
#include "kos/inference_worker.hpp"
#include "kos/node_agent.hpp"
#include "kos/node_hardware.hpp"
#include "kos/node_client.hpp"
#include "kos/node_server.hpp"
#include "kos/protocol.hpp"
#include "node.grpc.pb.h"

#include <arpa/inet.h>
#include <grpcpp/grpcpp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <functional>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

class SocketPair {
public:
    SocketPair() {
        int sockets[2]{};
        if (::socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) < 0) {
            throw std::runtime_error("socketpair failed");
        }
        first = sockets[0];
        second = sockets[1];
    }

    ~SocketPair() {
        if (first >= 0) {
            ::close(first);
        }
        if (second >= 0) {
            ::close(second);
        }
    }

    int first{-1};
    int second{-1};
};

class Socket {
public:
    explicit Socket(int value = -1) : descriptor(value) {}
    ~Socket() {
        if (descriptor >= 0) {
            ::close(descriptor);
        }
    }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Socket(Socket&& other) noexcept
        : descriptor(std::exchange(other.descriptor, -1)) {}
    Socket& operator=(Socket&&) = delete;

    int descriptor;
};

class FakeNodeRegistry final
    : public kos::node::v1::NodeRegistry::Service {
public:
    grpc::Status RegisterNode(
        grpc::ServerContext*,
        const kos::node::v1::RegisterNodeRequest* request,
        kos::node::v1::RegisterNodeResponse* response) override {
        std::lock_guard lock(mutex);
        ++registration_attempts;
        if (fail_first_registration && registration_attempts == 1) {
            return {grpc::StatusCode::UNAVAILABLE, "try again"};
        }
        registration = *request;
        response->set_node_id(request->node_id());
        response->set_status("ONLINE");
        response->set_registered_at_epoch_millis(1234);
        return grpc::Status::OK;
    }

    grpc::Status Heartbeat(
        grpc::ServerContext*,
        const kos::node::v1::HeartbeatRequest* request,
        kos::node::v1::HeartbeatResponse* response) override {
        std::lock_guard lock(mutex);
        ++heartbeat_attempts;
        if (fail_first_heartbeat && heartbeat_attempts == 1) {
            return {grpc::StatusCode::UNAVAILABLE, "try again"};
        }
        heartbeat = *request;
        response->set_node_id(request->node_id());
        response->set_status("ONLINE");
        response->set_last_heartbeat_epoch_millis(1234);
        return grpc::Status::OK;
    }

    std::mutex mutex;
    bool fail_first_registration{false};
    bool fail_first_heartbeat{false};
    std::uint32_t registration_attempts{0};
    std::uint32_t heartbeat_attempts{0};
    kos::node::v1::RegisterNodeRequest registration;
    kos::node::v1::HeartbeatRequest heartbeat;
};

#define CHECK(condition)                                                     \
    do {                                                                      \
        if (!(condition)) {                                                   \
            throw std::runtime_error(std::string("check failed: ") +          \
                                     #condition + " at line " +               \
                                     std::to_string(__LINE__));                \
        }                                                                     \
    } while (false)

void write_bytes(int socket_fd,
                 const std::uint8_t* data,
                 std::size_t size) {
    std::size_t sent = 0;
    while (sent < size) {
        const auto result = ::send(socket_fd, data + sent, size - sent, 0);
        if (result <= 0) {
            throw std::runtime_error("test socket write failed");
        }
        sent += static_cast<std::size_t>(result);
    }
}

void perform_handshake(int socket_fd, const std::string& node_id) {
    kos::send_frame(socket_fd, kos::make_message("hello", node_id));
    const auto response = kos::receive_frame(socket_fd);
    CHECK(response.has_value());
    kos::validate_envelope(*response);
    CHECK((*response)["type"] == "hello_ack");
    CHECK((*response)["peer_id"] == node_id);
}

void test_framing_handles_partial_and_consecutive_messages() {
    SocketPair pair;
    const auto message = kos::make_message("hello", "partial-client");
    const auto body = message.dump();
    const auto length = static_cast<std::uint32_t>(body.size());
    const std::array<std::uint8_t, 4> header{
        static_cast<std::uint8_t>((length >> 24) & 0xff),
        static_cast<std::uint8_t>((length >> 16) & 0xff),
        static_cast<std::uint8_t>((length >> 8) & 0xff),
        static_cast<std::uint8_t>(length & 0xff),
    };

    write_bytes(pair.first, header.data(), 1);
    write_bytes(pair.first, header.data() + 1, header.size() - 1);
    write_bytes(pair.first,
                reinterpret_cast<const std::uint8_t*>(body.data()), 3);
    write_bytes(pair.first,
                reinterpret_cast<const std::uint8_t*>(body.data() + 3),
                body.size() - 3);
    kos::send_frame(pair.first, kos::make_message("heartbeat", "partial-client"));

    const auto first = kos::receive_frame(pair.second);
    const auto second = kos::receive_frame(pair.second);
    CHECK(first.has_value());
    CHECK(second.has_value());
    CHECK(*first == message);
    CHECK((*second)["type"] == "heartbeat");
}

void test_framing_rejects_oversized_and_truncated_frames() {
    {
        SocketPair pair;
        const std::array<std::uint8_t, 4> oversized{
            0, 1, 0, 1,
        };
        write_bytes(pair.first, oversized.data(), oversized.size());
        bool rejected = false;
        try {
            static_cast<void>(kos::receive_frame(pair.second));
        } catch (const kos::ProtocolError&) {
            rejected = true;
        }
        CHECK(rejected);
    }
    {
        SocketPair pair;
        const std::array<std::uint8_t, 2> partial_header{0, 0};
        write_bytes(pair.first, partial_header.data(), partial_header.size());
        ::shutdown(pair.first, SHUT_WR);

        bool rejected = false;
        try {
            static_cast<void>(kos::receive_frame(pair.second));
        } catch (const kos::NetworkError&) {
            rejected = true;
        }
        CHECK(rejected);
    }
}

void test_linear_model_inference_and_validation() {
    const auto model = kos::load_linear_model(KOS_TEST_MODEL_PATH);
    CHECK(model.id == "lin-reg-v1");
    CHECK(std::abs(kos::infer(model, {2.5, 3.1, 4.0}) - 4.77) < 1e-10);

    bool rejected_wrong_shape = false;
    try {
        static_cast<void>(kos::infer(model, {1.0, 2.0}));
    } catch (const std::invalid_argument&) {
        rejected_wrong_shape = true;
    }
    CHECK(rejected_wrong_shape);
}

void test_node_agent_registers_inventory_and_sends_heartbeat() {
    FakeNodeRegistry registry;
    registry.fail_first_registration = true;
    registry.fail_first_heartbeat = true;
    int port = 0;
    grpc::ServerBuilder builder;
    builder.AddListeningPort("127.0.0.1:0", grpc::InsecureServerCredentials(),
                             &port);
    builder.RegisterService(&registry);
    auto server = builder.BuildAndStart();
    CHECK(server != nullptr);
    CHECK(port != 0);

    kos::run_node_agent({
        .coordinator_address = "127.0.0.1:" + std::to_string(port),
        .node_id = "node-agent-test",
        .heartbeat_interval = std::chrono::milliseconds(10),
        .heartbeat_count = 1,
    });
    server->Shutdown();

    const auto hardware = kos::detect_node_hardware();
    std::lock_guard lock(registry.mutex);
    CHECK(registry.registration.node_id() == "node-agent-test");
    CHECK(registry.registration_attempts == 2);
    CHECK(registry.registration.hostname() == hardware.hostname);
    CHECK(registry.registration.os_name() == hardware.os_name);
    CHECK(registry.registration.cpu_cores() == hardware.cpu_cores);
    CHECK(registry.registration.memory_bytes() == hardware.memory_bytes);
    CHECK(registry.heartbeat.node_id() == "node-agent-test");
    CHECK(registry.heartbeat_attempts == 2);
    CHECK(registry.heartbeat.sequence() == 1);
    CHECK(registry.heartbeat.available());
}

void test_server_handles_multiple_clients_and_reconnects() {
    kos::NodeServer server("127.0.0.1", 0, "test-server");
    server.start();
    CHECK(server.port() != 0);

    std::vector<Socket> clients;
    clients.reserve(4);
    for (int index = 0; index < 4; ++index) {
        clients.emplace_back(kos::connect_tcp(
            "127.0.0.1", server.port()));
        perform_handshake(clients.back().descriptor,
                          "worker-" + std::to_string(index));
    }

    for (std::size_t index = 0; index < clients.size(); ++index) {
        auto heartbeat =
            kos::make_message("heartbeat", "worker-" + std::to_string(index));
        heartbeat["sequence"] = static_cast<std::uint64_t>(1);
        kos::send_frame(clients[index].descriptor, heartbeat);
        const auto response = kos::receive_frame(clients[index].descriptor);
        CHECK(response.has_value());
        CHECK((*response)["type"] == "heartbeat_ack");
        CHECK((*response)["sequence"] == 1);
    }

    ::close(clients.front().descriptor);
    clients.front().descriptor = -1;
    Socket reconnected(kos::connect_tcp("127.0.0.1", server.port()));
    perform_handshake(reconnected.descriptor, "worker-reconnected");
    auto heartbeat =
        kos::make_message("heartbeat", "worker-reconnected");
    heartbeat["sequence"] = static_cast<std::uint64_t>(2);
    kos::send_frame(reconnected.descriptor, heartbeat);
    const auto response = kos::receive_frame(reconnected.descriptor);
    CHECK(response.has_value());
    CHECK((*response)["sequence"] == 2);

    for (auto& client : clients) {
        if (client.descriptor >= 0) {
            ::close(client.descriptor);
            client.descriptor = -1;
        }
    }
    ::close(reconnected.descriptor);
    reconnected.descriptor = -1;
    server.stop();
}

void test_coordinator_distributes_and_aggregates_inference() {
    kos::NodeServer coordinator("127.0.0.1", 0, "test-coordinator");
    coordinator.start();
    const auto model = kos::load_linear_model(KOS_TEST_MODEL_PATH);

    std::exception_ptr first_worker_error;
    std::exception_ptr second_worker_error;
    kos::InferenceWorkerOptions first_options{
        .host = "127.0.0.1",
        .port = coordinator.port(),
        .node_id = "inference-worker-a",
        .model_path = KOS_TEST_MODEL_PATH,
        .poll_interval = std::chrono::milliseconds(20),
    };
    auto second_options = first_options;
    second_options.node_id = "inference-worker-b";
    std::jthread first_worker([&](std::stop_token stop_token) {
        try {
            kos::run_inference_worker(first_options, stop_token);
        } catch (...) {
            first_worker_error = std::current_exception();
        }
    });
    std::jthread second_worker([&](std::stop_token stop_token) {
        try {
            kos::run_inference_worker(second_options, stop_token);
        } catch (...) {
            second_worker_error = std::current_exception();
        }
    });

    const auto worker_deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (coordinator.status()["worker_count"] != 2 &&
           std::chrono::steady_clock::now() < worker_deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(coordinator.status()["worker_count"] == 2);

    const std::vector<std::vector<double>> inputs{
        {2.5, 3.1, 4.0}, {1.0, 2.0, 3.0}, {4.0, 1.5, 2.0},
        {0.0, 0.0, 0.0}, {3.0, 2.0, 1.0}, {5.0, 4.0, 3.0},
    };
    const auto submitted = coordinator.submit_inference_job(model.id, inputs);
    const auto job_id = submitted["job_id"].get<std::string>();
    auto job = submitted;
    const auto job_deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (job["status"] != "completed" &&
           job["status"] != "failed" &&
           std::chrono::steady_clock::now() < job_deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        job = coordinator.inference_job_status(job_id);
    }

    const auto invalid_job =
        coordinator.submit_inference_job(model.id, {{1.0, 2.0}});
    const auto invalid_job_id =
        invalid_job["job_id"].get<std::string>();
    auto invalid_result = invalid_job;
    const auto invalid_deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (invalid_result["status"] != "failed" &&
           std::chrono::steady_clock::now() < invalid_deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        invalid_result = coordinator.inference_job_status(invalid_job_id);
    }

    first_worker.request_stop();
    second_worker.request_stop();
    first_worker.join();
    second_worker.join();
    coordinator.stop();

    if (first_worker_error) {
        std::rethrow_exception(first_worker_error);
    }
    if (second_worker_error) {
        std::rethrow_exception(second_worker_error);
    }
    CHECK(job["status"] == "completed");
    CHECK(job["items"].size() == inputs.size());
    std::vector<std::string> workers_used;
    for (std::size_t index = 0; index < inputs.size(); ++index) {
        const auto& item = job["items"][index];
        CHECK(item["status"] == "completed");
        CHECK(std::abs(item["prediction"].get<double>() -
                       kos::infer(model, inputs[index])) < 1e-10);
        const auto worker_id = item["worker_id"].get<std::string>();
        if (std::find(workers_used.begin(), workers_used.end(), worker_id) ==
            workers_used.end()) {
            workers_used.push_back(worker_id);
        }
    }
    CHECK(workers_used.size() == 2);
    CHECK(invalid_result["status"] == "failed");
    CHECK(invalid_result["items"][0]["error"].is_string());
}

void test_coordinator_requeues_work_after_worker_disconnect() {
    kos::NodeServer coordinator("127.0.0.1", 0, "test-coordinator");
    coordinator.start();
    const auto submitted = coordinator.submit_inference_job(
        "lin-reg-v1", {{2.5, 3.1, 4.0}});
    const auto job_id = submitted["job_id"].get<std::string>();

    Socket interrupted_worker(
        kos::connect_tcp("127.0.0.1", coordinator.port()));
    auto hello = kos::make_message("hello", "interrupted-worker");
    hello["role"] = "worker";
    hello["model_id"] = "lin-reg-v1";
    kos::send_frame(interrupted_worker.descriptor, hello);
    const auto hello_ack = kos::receive_frame(interrupted_worker.descriptor);
    CHECK(hello_ack.has_value());
    CHECK((*hello_ack)["type"] == "hello_ack");
    kos::send_frame(interrupted_worker.descriptor,
                    kos::make_message("request_task", "interrupted-worker"));
    const auto task = kos::receive_frame(interrupted_worker.descriptor);
    CHECK(task.has_value());
    CHECK((*task)["type"] == "infer_task");
    CHECK((*task)["job_id"] == job_id);
    ::close(interrupted_worker.descriptor);
    interrupted_worker.descriptor = -1;

    std::exception_ptr recovery_worker_error;
    kos::InferenceWorkerOptions options{
        .host = "127.0.0.1",
        .port = coordinator.port(),
        .node_id = "recovery-worker",
        .model_path = KOS_TEST_MODEL_PATH,
        .poll_interval = std::chrono::milliseconds(20),
    };
    std::jthread recovery_worker([&](std::stop_token stop_token) {
        try {
            kos::run_inference_worker(options, stop_token);
        } catch (...) {
            recovery_worker_error = std::current_exception();
        }
    });

    auto job = submitted;
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (job["status"] != "completed" &&
           job["status"] != "failed" &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        job = coordinator.inference_job_status(job_id);
    }
    recovery_worker.request_stop();
    recovery_worker.join();
    coordinator.stop();

    if (recovery_worker_error) {
        std::rethrow_exception(recovery_worker_error);
    }
    CHECK(job["status"] == "completed");
    CHECK(job["items"][0]["worker_id"] == "recovery-worker");
}

void test_client_reconnects_after_server_restart() {
    kos::NodeServer first_server("127.0.0.1", 0, "test-server");
    first_server.start();
    const auto port = first_server.port();

    kos::NodeClientOptions options{
        .host = "127.0.0.1",
        .port = port,
        .node_id = "reconnecting-client",
        .heartbeat_count = 4,
        .heartbeat_interval = std::chrono::milliseconds(50),
    };
    std::exception_ptr client_error;
    std::thread client([&] {
        try {
            kos::run_node_client(options);
        } catch (...) {
            client_error = std::current_exception();
        }
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(130));
    first_server.stop();
    std::this_thread::sleep_for(std::chrono::milliseconds(250));

    kos::NodeServer restarted_server("127.0.0.1", port, "test-server");
    restarted_server.start();
    client.join();
    restarted_server.stop();

    if (client_error) {
        std::rethrow_exception(client_error);
    }
}

}  // namespace

int main() {
    const std::vector<std::pair<std::string, std::function<void()>>> tests{
        {"framing partial and consecutive messages",
         test_framing_handles_partial_and_consecutive_messages},
        {"framing rejects invalid frames",
         test_framing_rejects_oversized_and_truncated_frames},
        {"linear model inference and validation",
         test_linear_model_inference_and_validation},
        {"node agent registration and heartbeat",
         test_node_agent_registers_inventory_and_sends_heartbeat},
        {"server multi-client and reconnect",
         test_server_handles_multiple_clients_and_reconnects},
        {"coordinator distributes and aggregates inference",
         test_coordinator_distributes_and_aggregates_inference},
        {"coordinator requeues a task after worker disconnect",
         test_coordinator_requeues_work_after_worker_disconnect},
        {"client reconnects after server restart",
         test_client_reconnects_after_server_restart},
    };

    int failures = 0;
    for (const auto& [name, test] : tests) {
        try {
            test();
            std::cout << "PASS " << name << '\n';
        } catch (const std::exception& error) {
            ++failures;
            std::cerr << "FAIL " << name << ": " << error.what() << '\n';
        }
    }
    return failures == 0 ? 0 : 1;
}
