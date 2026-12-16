#pragma once

#include <cstddef>
#include <span>

#include "CPU/Tensor.hpp"

namespace nn::cpu {

float crossEntropy(const Tensor &probabilities, std::span<const std::size_t> labels);

Tensor crossEntropyBackward(const Tensor &probabilities, std::span<const std::size_t> labels);

} // namespace nn::cpu
