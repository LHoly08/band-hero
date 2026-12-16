#pragma once

#include "CPU/Tensor.hpp"

namespace nn::cpu {

[[nodiscard]]
Tensor matmul(const Tensor &a, const Tensor &b);

} // namespace nn::cpu
