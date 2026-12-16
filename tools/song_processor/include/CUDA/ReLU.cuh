#pragma once

#include "CUDA/Tensor.cuh"

namespace nn::cuda {

class ReLU {
public:
  Tensor forward(const Tensor &input);
  Tensor backward(const Tensor &gradient) const;

private:
  const Tensor *m_input{nullptr};
};

} // namespace nn::cuda
