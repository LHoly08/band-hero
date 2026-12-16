#pragma once

#include <vector>

#include "CPU/Tensor.hpp"

std::vector<float> spectralFlux(const nn::cpu::Tensor& spectrogram, bool useLogCompression = true);