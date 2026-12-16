#pragma once

#include "CPU/Tensor.hpp"

namespace nn::cpu {

[[nodiscard]]
Tensor softmax(const Tensor& input);

} // namespace nn::cpu
