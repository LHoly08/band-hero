#pragma once

#include <cstddef>
#include <utility>

#include "CUDA/CudaCheck.cuh"
#include "CPU/Tensor.hpp"

namespace nn::cuda {

class Tensor {
public:
  Tensor(std::size_t rows, std::size_t cols) : m_rows(rows), m_cols(cols) {
    if (rows && cols) {
      CUDA_CHECK(cudaMalloc(&m_data, sizeBytes()));
    }
  }

  Tensor(const nn::cpu::Tensor &tensor) : Tensor(tensor.rows(), tensor.cols()) {
    CUDA_CHECK(
        cudaMemcpy(m_data, tensor.data(), sizeBytes(), cudaMemcpyHostToDevice));
  }

  ~Tensor() {
    if (m_data != nullptr) {
      CUDA_CHECK(cudaFree(m_data));
    }
  }

  Tensor(const Tensor &) = delete;

  Tensor &operator=(const Tensor &) = delete;

  Tensor(Tensor &&other) noexcept
      : m_data(std::exchange(other.m_data, nullptr)),
        m_rows(std::exchange(other.m_rows, 0)),
        m_cols(std::exchange(other.m_cols, 0)) {}

  Tensor &operator=(Tensor &&other) {
    if (this == &other) {
      return *this;
    }

    if (m_data != nullptr) {
      CUDA_CHECK(cudaFree(m_data));
    }

    m_data = std::exchange(other.m_data, nullptr);
    m_rows = std::exchange(other.m_rows, 0);
    m_cols = std::exchange(other.m_cols, 0);

    return *this;
  }

  [[nodiscard]]
  float *data() noexcept {
    return m_data;
  }

  [[nodiscard]]
  const float *data() const noexcept {
    return m_data;
  }

  [[nodiscard]]
  std::size_t rows() const noexcept {
    return m_rows;
  }

  [[nodiscard]]
  std::size_t cols() const noexcept {
    return m_cols;
  }

  [[nodiscard]]
  std::size_t size() const noexcept {
    return m_rows * m_cols;
  }

  [[nodiscard]]
  std::size_t sizeBytes() const noexcept {
    return size() * sizeof(float);
  }

private:
  float *m_data{nullptr};
  std::size_t m_rows{};
  std::size_t m_cols{};
};

} // namespace nn::cuda
