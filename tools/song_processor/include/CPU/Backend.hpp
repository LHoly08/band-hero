#pragma once

#include <algorithm>
#include <cstddef>
#include <random>

#include "CPU/Matmul.hpp"
#include "CPU/Tensor.hpp"

namespace nn::cpu {

struct Backend {
  using Tensor = nn::cpu::Tensor;

  static Tensor matmul(const Tensor &a, const Tensor &b) {
    return nn::cpu::matmul(a, b);
  }

  static void addBias(Tensor &output, const Tensor &bias) {
    for (std::size_t i{}; i < output.rows(); ++i) {
      for (std::size_t j{}; j < output.cols(); ++j) {
        output(i, j) += bias(0, j);
      }
    }
  }

  static void relu(Tensor &output) {
    for (std::size_t i{}; i < output.size(); ++i) {
      output.data()[i] = std::max(0.0f, output.data()[i]);
    }
  }

  static Tensor makeWeights(std::size_t rows, std::size_t cols) {
    Tensor weights(rows, cols);

    std::mt19937 rng{std::random_device{}()};
    std::normal_distribution<float> dist{0.0f, 0.01f};

    for (std::size_t i = 0; i < rows; ++i) {
      for (std::size_t j = 0; j < cols; ++j) {
        weights(i, j) = dist(rng);
      }
    }

    return weights;
  }

  static Tensor zeros(std::size_t rows, std::size_t cols) {
    Tensor zeros(rows, cols);

    return zeros;
  }
};

} // namespace nn::cpu
