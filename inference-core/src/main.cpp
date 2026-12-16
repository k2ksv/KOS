#include "kos/inference.hpp"

#include <iostream>
#include <vector>

int main() {
    const auto model = kos::load_linear_model(KOS_MODEL_PATH);
    std::vector<double> features = {2.5, 3.1, 4.0};
    const double prediction = kos::infer(model, features);
    std::cout << "Loaded model: " << model.id << '\n'
              << "Prediction: " << prediction << '\n';
    return 0;
}