#pragma once

#include <cstddef>
#include <istream>
#include <ostream>

#include "CPU/Tensor.hpp"
#include "CUDA/Tensor.cuh"

namespace nn::cuda {

class Linear {
public:
  Linear(std::size_t inputSize, std::size_t outputSize);

  Linear(const nn::cpu::Tensor &weights, const nn::cpu::Tensor &bias);

  [[nodiscard]]
  Tensor forward(const Tensor &input);

  [[nodiscard]]
  Tensor backward(const Tensor &gradient, float learningRate);

  void save(std::ostream &out) const;

  [[nodiscard]]
  static Linear load(std::istream &in);

private:
  Tensor m_weights;
  Tensor m_bias;

  const Tensor *m_input{nullptr};
};

} // namespace nn::cuda
