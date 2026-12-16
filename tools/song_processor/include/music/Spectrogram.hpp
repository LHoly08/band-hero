#pragma once

#include <cstddef>

#include "CPU/Tensor.hpp"
#include "music/Audio.hpp"

inline constexpr std::size_t STFTFFTSize = 2048;
inline constexpr std::size_t STFTHopSize = 512;

nn::cpu::Tensor stft(const Audio& audio);
