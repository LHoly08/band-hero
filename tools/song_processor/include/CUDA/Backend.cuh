#pragma once

#include <cstddef>

#include "CUDA/Matmul.cuh"

namespace nn::cuda {

struct Backend {
  using Tensor = nn::cuda::Tensor;

  static Tensor matmul(const Tensor &a, const Tensor &b) {
    return nn::cuda::matmulTiled(a, b);
  }

  static void addBias(Tensor &output, const Tensor &bias);

  static void relu(Tensor &output);

  static Tensor makeWeights(std::size_t rows, std::size_t cols);

  static Tensor zeros(std::size_t rows, std::size_t cols) {

    Tensor zeros(rows, cols);
    CUDA_CHECK(cudaMemset(zeros.data(), 0, zeros.sizeBytes()));

    return zeros;
  }
};

} // namespace nn::cuda
