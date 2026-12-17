#include <concepts>
#include <cstddef>
#include <iostream>
#include <stdexcept>

#include "shared/NeuralNetwork.hpp"

namespace {
using CPU = BackendFor<^^Backends::CPU>;
static_assert(std::same_as<CPU, nn::cpu::Backend>);
static_assert(NeuralNetworkBackend<CPU>);

bool check(std::size_t m, std::size_t k, std::size_t n) {
    nn::cpu::Tensor a(m, k), b(k, n);
    for (std::size_t i = 0; i < a.size(); ++i)
        a.data()[i] = (static_cast<int>(i * 13 % 31) - 15) / 16.0f;
    for (std::size_t i = 0; i < b.size(); ++i)
        b.data()[i] = (static_cast<int>(i * 11 % 29) - 14) / 16.0f;

    const auto result = CPU::matmul(a, b);
    if (result.rows() != m || result.cols() != n)
        return false;
    for (std::size_t i = 0; i < m; ++i) {
        for (std::size_t j = 0; j < n; ++j) {
            // Binary fractions keep these reference sums exactly representable.
            float expected = 0;
            for (std::size_t p = 0; p < k; ++p)
                expected += a(i, p) * b(p, j);
            if (result(i, j) != expected) {
                std::cerr << "Mismatch at (" << i << ", " << j << ") for " << m << " x " << k
                          << " x " << n << '\n';
                return false;
            }
        }
    }
    return true;
}
}

int main() {
    if (!check(0, 7, 9) || !check(7, 0, 9) || !check(7, 9, 0) || !check(1, 784, 128) ||
        !check(3, 5, 3) || !check(7, 19, 151) || !check(128, 128, 128) || !check(131, 135, 127))
        return 1;

    // Cross the blocking threshold with partial K, row and SIMD blocks.
    if (!check(515, 513, 527))
        return 1;

    // Exercise every remainder after a 16-lane pack, including 10-class outputs.
    for (std::size_t cols = 1; cols <= 33; ++cols) {
        if (!check(1, 21, cols) || !check(115, 17, cols))
            return 1;
    }

    try {
        (void)nn::cpu::matmul(nn::cpu::Tensor(2, 3), nn::cpu::Tensor(4, 2));
        return 1;
    } catch (const std::invalid_argument&) {
        return 0;
    }
}
