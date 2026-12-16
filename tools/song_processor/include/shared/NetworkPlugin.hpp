#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>

// V1 ABI. All buffers belong to the caller. No C++ objects cross the DLL boundary.
struct DenseRequest {
    const float* input;
    const float* weights;
    const float* bias;
    float* output;
    std::uint32_t rows, inputs, outputs, relu;
};

using DenseFunction = int (*)(const DenseRequest*, char*, std::size_t) noexcept;
using MnistFunction = int (*)(int, char*, std::size_t) noexcept;

#ifdef _WIN32
#define NETWORK_EXPORT extern "C" __declspec(dllexport)
#else
#define NETWORK_EXPORT extern "C" __attribute__((visibility("default")))
#endif

template <class F> int runPlugin(char* error, std::size_t capacity, F function) noexcept {
    try {
        function();
        return 0;
    } catch (const std::exception& e) {
        std::snprintf(error, capacity, "%s", e.what());
    } catch (...) {
        std::snprintf(error, capacity, "Unknown network backend error");
    }
    return 1;
}
