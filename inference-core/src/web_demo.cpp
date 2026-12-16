#include "kos/framing.hpp"
#include "kos/node_server.hpp"

#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstring>
#include <fstream>
#include <iostream>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr std::uint16_t kHttpPort = 8081;
constexpr std::uint16_t kNodePort = 9000;
constexpr std::size_t kMaxHeaderSize = 8192;
constexpr std::size_t kMaxBodySize = 16 * 1024;

volatile std::sig_atomic_t stop_requested = 0;

void handle_signal(int) {
    stop_requested = 1;
}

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

struct HttpRequest {
    std::string method;
    std::string path;
    std::string body;
};

std::string trim(std::string value) {
    const auto not_space = [](unsigned char character) {
        return std::isspace(character) == 0;
    };
    const auto first = std::find_if(value.begin(), value.end(), not_space);
    const auto last = std::find_if(value.rbegin(), value.rend(), not_space).base();
    if (first >= last) {
        return {};
    }
    return std::string(first, last);
}

std::string lowercase(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char character) {
                       return static_cast<char>(std::tolower(character));
                   });
    return value;
}

HttpRequest read_request(int socket_fd) {
    std::string data;
    std::size_t header_end = std::string::npos;
    std::size_t content_length = 0;
    bool headers_parsed = false;
    char buffer[2048];

    while (true) {
        const auto received = ::recv(socket_fd, buffer, sizeof(buffer), 0);
        if (received == 0) {
            throw std::runtime_error("HTTP client closed the connection");
        }
        if (received < 0) {
            if (errno == EINTR) {
                continue;
            }
            throw std::runtime_error(std::string("HTTP read failed: ") +
                                     std::strerror(errno));
        }
        data.append(buffer, static_cast<std::size_t>(received));

        if (!headers_parsed) {
            header_end = data.find("\r\n\r\n");
            if (header_end == std::string::npos) {
                if (data.size() > kMaxHeaderSize) {
                    throw std::invalid_argument("HTTP headers are too large");
                }
                continue;
            }
            if (header_end > kMaxHeaderSize) {
                throw std::invalid_argument("HTTP headers are too large");
            }

            const auto header_block = data.substr(0, header_end);
            std::istringstream lines(header_block);
            std::string request_line;
            if (!std::getline(lines, request_line)) {
                throw std::invalid_argument("HTTP request line is missing");
            }
            std::istringstream request_parts(request_line);
            HttpRequest request;
            std::string version;
            if (!(request_parts >> request.method >> request.path >> version) ||
                (version != "HTTP/1.0" && version != "HTTP/1.1")) {
                throw std::invalid_argument("HTTP request line is invalid");
            }

            bool saw_content_length = false;
            std::string line;
            while (std::getline(lines, line)) {
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                const auto colon = line.find(':');
                if (colon == std::string::npos) {
                    throw std::invalid_argument("HTTP header is invalid");
                }
                const auto name = lowercase(trim(line.substr(0, colon)));
                const auto value = trim(line.substr(colon + 1));
                if (name == "transfer-encoding") {
                    throw std::invalid_argument(
                        "HTTP transfer encoding is not supported");
                }
                if (name == "content-length") {
                    if (saw_content_length) {
                        throw std::invalid_argument(
                            "duplicate HTTP content length");
                    }
                    const auto parsed =
                        std::from_chars(value.data(),
                                        value.data() + value.size(),
                                        content_length);
                    if (parsed.ec != std::errc{} ||
                        parsed.ptr != value.data() + value.size()) {
                        throw std::invalid_argument(
                            "HTTP content length is invalid");
                    }
                    saw_content_length = true;
                }
            }
            if (content_length > kMaxBodySize) {
                throw std::invalid_argument("HTTP request body is too large");
            }
            headers_parsed = true;

            const auto total_size = header_end + 4 + content_length;
            if (data.size() >= total_size) {
                request.body = data.substr(header_end + 4, content_length);
                return request;
            }
        } else if (data.size() >= header_end + 4 + content_length) {
            std::istringstream lines(data.substr(0, header_end));
            std::string request_line;
            std::getline(lines, request_line);
            std::istringstream request_parts(request_line);
            HttpRequest request;
            std::string version;
            request_parts >> request.method >> request.path >> version;
            request.body = data.substr(header_end + 4, content_length);
            return request;
        }

        if (data.size() > kMaxHeaderSize + kMaxBodySize) {
            throw std::invalid_argument("HTTP request is too large");
        }
    }
}

void send_all(int socket_fd, std::string_view data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        const auto result =
            ::send(socket_fd, data.data() + sent, data.size() - sent,
                   MSG_NOSIGNAL);
        if (result > 0) {
            sent += static_cast<std::size_t>(result);
            continue;
        }
        if (result < 0 && errno == EINTR) {
            continue;
        }
        throw std::runtime_error(std::string("HTTP write failed: ") +
                                 std::strerror(errno));
    }
}

void send_response(int socket_fd,
                   int status,
                   std::string_view reason,
                   std::string_view content_type,
                   std::string_view body) {
    std::ostringstream headers;
    headers << "HTTP/1.1 " << status << ' ' << reason << "\r\n"
            << "Content-Type: " << content_type << "\r\n"
            << "Content-Length: " << body.size() << "\r\n"
            << "Cache-Control: no-store\r\n"
            << "X-Content-Type-Options: nosniff\r\n"
            << "Connection: close\r\n\r\n";
    send_all(socket_fd, headers.str());
    send_all(socket_fd, body);
}

void send_json(int socket_fd, int status, std::string_view reason,
               const nlohmann::json& body) {
    send_response(socket_fd, status, reason, "application/json; charset=utf-8",
                  body.dump());
}

void handle_request(int socket_fd,
                    const HttpRequest& request,
                    kos::NodeServer& coordinator,
                    const std::string& page) {
    if (request.method == "GET" && request.path == "/") {
        send_response(socket_fd, 200, "OK", "text/html; charset=utf-8", page);
        return;
    }
    if (request.method == "GET" && request.path == "/api/status") {
        send_json(socket_fd, 200, "OK", coordinator.status());
        return;
    }
    if (request.method == "POST" && request.path == "/api/jobs") {
        nlohmann::json body;
        try {
            body = nlohmann::json::parse(request.body);
        } catch (const nlohmann::json::exception&) {
            send_json(socket_fd, 400, "Bad Request",
                      {{"error", "Request body must be valid JSON"}});
            return;
        }
        if (!body.is_object() || !body.contains("model_id") ||
            !body["model_id"].is_string() || !body.contains("inputs") ||
            !body["inputs"].is_array()) {
            send_json(socket_fd, 400, "Bad Request",
                      {{"error", "Provide a model_id and inputs array"}});
            return;
        }

        try {
            const auto model_id = body["model_id"].get<std::string>();
            std::vector<std::vector<double>> inputs;
            inputs.reserve(body["inputs"].size());
            for (const auto& row : body["inputs"]) {
                if (!row.is_array()) {
                    throw std::invalid_argument(
                        "each input row must be an array of numbers");
                }
                std::vector<double> features;
                features.reserve(row.size());
                for (const auto& feature : row) {
                    if (!feature.is_number()) {
                        throw std::invalid_argument(
                            "input features must be numeric");
                    }
                    features.push_back(feature.get<double>());
                }
                inputs.push_back(std::move(features));
            }
            send_json(socket_fd, 202, "Accepted",
                      coordinator.submit_inference_job(model_id,
                                                       std::move(inputs)));
        } catch (const std::invalid_argument& error) {
            send_json(socket_fd, 400, "Bad Request",
                      {{"error", error.what()}});
        }
        return;
    }
    constexpr std::string_view job_prefix = "/api/jobs/";
    if (request.method == "GET" &&
        request.path.starts_with(job_prefix)) {
        try {
            send_json(socket_fd, 200, "OK",
                      coordinator.inference_job_status(
                          request.path.substr(job_prefix.size())));
        } catch (const std::out_of_range&) {
            send_json(socket_fd, 404, "Not Found",
                      {{"error", "Inference job was not found"}});
        }
        return;
    }
    if (request.method != "GET" && request.method != "POST") {
        send_json(socket_fd, 405, "Method Not Allowed",
                  {{"error", "Only GET and POST are supported"}});
        return;
    }
    send_json(socket_fd, 404, "Not Found", {{"error", "Route not found"}});
}

std::string load_page() {
    std::ifstream input(KOS_WEB_DEMO_HTML_PATH);
    if (!input) {
        throw std::runtime_error("could not load the browser demo page");
    }
    std::ostringstream contents;
    contents << input.rdbuf();
    return contents.str();
}

void serve_http(int listener,
                kos::NodeServer& coordinator,
                const std::string& page) {
    while (stop_requested == 0) {
        pollfd event{listener, POLLIN, 0};
        const int poll_result = ::poll(&event, 1, 200);
        if (poll_result == 0) {
            continue;
        }
        if (poll_result < 0) {
            if (errno == EINTR) {
                continue;
            }
            throw std::runtime_error(std::string("HTTP poll failed: ") +
                                     std::strerror(errno));
        }
        if ((event.revents & POLLIN) == 0) {
            continue;
        }

        const int client = ::accept(listener, nullptr, nullptr);
        if (client < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            throw std::runtime_error(std::string("HTTP accept failed: ") +
                                     std::strerror(errno));
        }
        Socket client_socket(client);
        try {
            kos::set_socket_timeouts(client, 3);
            const auto request = read_request(client);
            handle_request(client, request, coordinator, page);
        } catch (const std::exception& error) {
            std::cerr << "HTTP request failed: " << error.what() << '\n';
            try {
                send_json(client, 400, "Bad Request",
                          {{"error", "Invalid HTTP request"}});
            } catch (const std::exception& send_error) {
                std::cerr << "could not send HTTP error: " << send_error.what()
                          << '\n';
            }
        }
    }
}

}  // namespace

int main() {
    try {
        std::signal(SIGINT, handle_signal);
        std::signal(SIGTERM, handle_signal);

        kos::NodeServer node_server("127.0.0.1", kNodePort, "node-a");
        node_server.start();

        std::uint16_t http_port = 0;
        Socket listener(kos::create_tcp_listener("127.0.0.1", kHttpPort,
                                                 http_port));
        const auto page = load_page();

        std::cout << "KOS inference demo: http://127.0.0.1:" << http_port << '\n'
                  << "Coordinator TCP: 127.0.0.1:" << node_server.port() << '\n';
        serve_http(listener.get(), node_server, page);
        node_server.stop();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
}
