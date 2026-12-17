#pragma once

#include <cstdint>
#include <span>
#include <vector>

inline constexpr float DefaultOnsetMargin = 5.0f;

// Returns window-center timestamps in seconds.
std::vector<double> detectOnsets(std::span<const float> flux, std::uint32_t sampleRate,
                                 float margin = DefaultOnsetMargin);