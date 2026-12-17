#include "music/DetectOnsets.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

void require(bool condition)
{
    if (!condition) {
        throw std::runtime_error{"Onset detection check failed"};
    }
}

int main()
{
    // The default rejects a weak peak that an explicit zero margin accepts.
    std::vector<float> flux(40, 0.0f);
    flux[10] = 4.0f;
    require(detectOnsets(flux, 44100).empty());
    require(detectOnsets(flux, 44100, 0.0f).size() == 1);

    // Close peaks retain the stronger one; separated peaks remain separate.
    flux[10] = 10.0f;
    flux[12] = 20.0f;
    flux[30] = 15.0f;
    for (const auto sampleRate : {44100u, 48000u}) {
        const auto onsets = detectOnsets(flux, sampleRate);
        require(onsets.size() == 2);
        // Check window centers at both sample rates (no fixed ms offset).
        require(std::abs(onsets[0] - 7168.0 / sampleRate) < 1e-12);
        require(std::abs(onsets[1] - 16384.0 / sampleRate) < 1e-12);
    }
    require(detectOnsets(std::vector<float>(40, 0.0f), 44100).empty());
    std::cout << "Onset default margin and window-center timing checks passed\n";
}
