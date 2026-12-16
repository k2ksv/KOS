#include "kos/inference.hpp"

#include "kos/protocol.hpp"
#include "nlohmann/json.hpp"

#include <cmath>
#include <fstream>
#include <stdexcept>

namespace kos {

LinearModel load_linear_model(const std::string& path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("could not open model file: " + path);
    }

    nlohmann::json document;
    try {
        input >> document;
    } catch (const nlohmann::json::exception& error) {
        throw std::invalid_argument(std::string("invalid model JSON: ") +
                                    error.what());
    }

    if (!document.is_object() || !document.contains("model") ||
        !document["model"].is_string() || !document.contains("weights") ||
        !document["weights"].is_array() || !document.contains("bias") ||
        !document["bias"].is_number()) {
        throw std::invalid_argument("model must contain id, weights, and bias");
    }

    LinearModel model{
        .id = document["model"].get<std::string>(),
        .weights = {},
        .bias = document["bias"].get<double>(),
    };
    if (!is_valid_node_id(model.id) || !std::isfinite(model.bias) ||
        document["weights"].empty()) {
        throw std::invalid_argument("model metadata or weights are invalid");
    }

    model.weights.reserve(document["weights"].size());
    for (const auto& weight : document["weights"]) {
        if (!weight.is_number()) {
            throw std::invalid_argument("model weights must be numeric");
        }
        const auto value = weight.get<double>();
        if (!std::isfinite(value)) {
            throw std::invalid_argument("model weights must be finite");
        }
        model.weights.push_back(value);
    }
    return model;
}

double infer(const LinearModel& model, const std::vector<double>& features) {
    if (features.size() != model.weights.size()) {
        throw std::invalid_argument("feature count does not match model");
    }
    double prediction = model.bias;
    for (std::size_t index = 0; index < features.size(); ++index) {
        if (!std::isfinite(features[index])) {
            throw std::invalid_argument("features must be finite");
        }
        prediction += model.weights[index] * features[index];
    }
    if (!std::isfinite(prediction)) {
        throw std::overflow_error("inference prediction is not finite");
    }
    return prediction;
}

}  // namespace kos
