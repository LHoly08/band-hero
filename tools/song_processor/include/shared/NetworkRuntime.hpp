#pragma once

#include <string_view>

#include "CPU/Tensor.hpp"
#include "shared/NetworkPlugin.hpp"

class NetworkRuntime {
public:
    explicit NetworkRuntime(std::string_view backend);
    ~NetworkRuntime();
    NetworkRuntime(const NetworkRuntime&) = delete;
    NetworkRuntime& operator=(const NetworkRuntime&) = delete;

    nn::cpu::Tensor dense(const nn::cpu::Tensor& input, const nn::cpu::Tensor& weights,
                          const nn::cpu::Tensor& bias, bool relu) const;
    void mnist(bool train) const;

private:
    void* m_library{};
    DenseFunction m_dispatch{};
    MnistFunction m_cudaMnist{};
};
