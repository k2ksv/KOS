#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>

#include "nlohmann/json.hpp"

namespace kos {

inline constexpr std::uint32_t kProtocolVersion = 1;
inline constexpr std::uint32_t kMaxFrameSize = 64 * 1024;

class ProtocolError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

inline bool is_valid_node_id(const std::string& value) {
    if (value.empty() || value.size() > 64) {
        return false;
    }

    for (std::size_t index = 0; index < value.size(); ++index) {
        const char character = value[index];
        const bool alphanumeric =
            (character >= 'a' && character <= 'z') ||
            (character >= 'A' && character <= 'Z') ||
            (character >= '0' && character <= '9');
        if (!alphanumeric && character != '-' && character != '_' &&
            character != '.') {
            return false;
        }
        if (index == 0 && !alphanumeric) {
            return false;
        }
    }
    return true;
}

inline nlohmann::json make_message(const std::string& type,
                                   const std::string& node_id) {
    return {
        {"version", kProtocolVersion},
        {"type", type},
        {"node_id", node_id},
    };
}

inline void validate_envelope(const nlohmann::json& message) {
    if (!message.is_object() ||
        !message.contains("version") ||
        !message["version"].is_number_integer() ||
        !message.contains("type") ||
        !message["type"].is_string() ||
        !message.contains("node_id") ||
        !message["node_id"].is_string()) {
        throw ProtocolError("message has an invalid envelope");
    }

    const bool version_matches =
        message["version"].is_number_unsigned()
            ? message["version"].get<std::uint64_t>() == kProtocolVersion
            : message["version"].get<std::int64_t>() == kProtocolVersion;
    if (!version_matches) {
        throw ProtocolError("unsupported protocol version");
    }

    if (!is_valid_node_id(message["node_id"].get<std::string>())) {
        throw ProtocolError("message has an invalid node identity");
    }
}

}  // namespace kos
