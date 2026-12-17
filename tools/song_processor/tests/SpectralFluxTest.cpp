#include "music/SpectralFlux.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

void require(bool condition)
{
    if (!condition) {
        throw std::runtime_error{"Spectral flux check failed"};
    }
}

int main()
{
    nn::cpu::Tensor frames{4, 4};
    const float values[]{2, 5, 1, 3, 6, 4, 3, 3, 6, 4, 3, 3, 1, 2, 1, 0};
    for (std::size_t i{}; i < frames.size(); ++i) {
        frames.data()[i] = values[i];
    }
    const nn::cpu::Tensor original = frames;
    const auto raw = spectralFlux(frames, false);
    require(raw.size() == 4 && raw[0] == 0 && raw[1] == 6 &&
        raw[2] == 0 && raw[3] == 0);
    const auto compressed = spectralFlux(frames);
    const float expected = std::log(7.0f / 3.0f) + std::log(4.0f / 2.0f);
    require(compressed[0] == 0 && std::abs(compressed[1] - expected) < 1e-6f &&
        compressed[2] == 0 && compressed[3] == 0);
    for (std::size_t i{}; i < frames.size(); ++i) {
        require(frames.data()[i] == original.data()[i]);
    }
    require(spectralFlux(nn::cpu::Tensor{0, 4}).empty());
    require(spectralFlux(nn::cpu::Tensor{1, 4})[0] == 0);
    std::cout << "Spectral flux checks passed\n";
}
