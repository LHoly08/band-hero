#pragma once

#include "CPU/Tensor.hpp"
#include "CUDA/Tensor.cuh"

namespace nn::cuda {

[[nodiscard]]
nn::cpu::Tensor matmul(const nn::cpu::Tensor &a, const nn::cpu::Tensor &b);

[[nodiscard]]
Tensor matmul(const Tensor &a, const Tensor &b);

[[nodiscard]]
Tensor matmulTiled(const Tensor &a, const Tensor &b);

} // namespace nn::cuda
