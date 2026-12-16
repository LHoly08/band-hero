#pragma once

#include "CUDA/Tensor.cuh"

namespace nn::cuda {

[[nodiscard]]
Tensor softmax(const Tensor &input);

} // namespace nn::cuda
