#pragma once

#include <cstddef>
#include <span>

#include "CUDA/Tensor.cuh"

namespace nn::cuda {

float crossEntropy(const Tensor &probabilities,
                   std::span<const std::size_t> labels);

Tensor crossEntropyBackward(const Tensor &probabilities,
                            std::span<const std::size_t> labels);

} // namespace nn::cuda
