#pragma once

#include "CUDA/Tensor.cuh"

namespace nn::cuda {

Tensor transpose(const Tensor &input);

} // namespace nn::cuda
