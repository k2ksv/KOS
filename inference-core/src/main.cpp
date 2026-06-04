#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include "nlohmann/json.hpp"

using json = nlohmann::json;

double infer(const std::vector<double>& weights, double bias,
             const std::vector<double>& features) {
    double result = bias;
    for (size_t i = 0; i < weights.size(); i++)
        result += weights[i] * features[i];
    return result;
}

int main() {
    // Load model weights
    std::ifstream f("../../models/lin-reg-v1.json");
    if (!f.is_open()) {
        std::cerr << "Error: could not open weights file" << std::endl;
        return 1;
    }

    json model = json::parse(f);
    std::vector<double> weights = model["weights"];
    double bias = model["bias"];

    std::cout << "Loaded model: " << model["model"] << std::endl;

    // Sample input features
    std::vector<double> features = {2.5, 3.1, 4.0};

    // Run inference
    double prediction = infer(weights, bias, features);
    std::cout << "Prediction: " << prediction << std::endl;

    return 0;
}