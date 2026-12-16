#pragma once

#include <string>
#include <vector>

namespace kos {

struct LinearModel {
    std::string id;
    std::vector<double> weights;
    double bias;
};

LinearModel load_linear_model(const std::string& path);
double infer(const LinearModel& model, const std::vector<double>& features);

}  // namespace kos
