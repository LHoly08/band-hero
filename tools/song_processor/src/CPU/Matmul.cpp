#include <algorithm>
#include <array>
#include <cstddef>
#include <simd>
#include <span>
#include <stdexcept>
#include <thread>
#include <vector>

#include "CPU/Matmul.hpp"

namespace nn::cpu {
namespace {

constexpr std::size_t BlockRows = 4;

// Reuse each pack from B across independent output rows.
template <std::size_t Rows, int Width>
void multiplyColumns(const Tensor& a, const Tensor& b, Tensor& result, std::size_t i,
                     std::size_t& j) {
    using Pack = std::simd::vec<float, Width>;
    constexpr std::size_t PackWidth = Pack::size();
    for (; j + PackWidth <= b.cols(); j += PackWidth) {
        std::array<Pack, Rows> sums;
        sums.fill(Pack(0.0f));
        for (std::size_t k = 0; k < a.cols(); ++k) {
            const auto right = std::simd::unchecked_load<Pack>(std::span{&b(k, j), PackWidth});
            for (std::size_t r = 0; r < Rows; ++r)
                sums[r] += Pack(a(i + r, k)) * right;
        }
        for (std::size_t r = 0; r < Rows; ++r)
            std::simd::unchecked_store(sums[r], std::span{&result(i + r, j), PackWidth});
    }
}

template <std::size_t Rows>
void multiplyBlock(const Tensor& a, const Tensor& b, Tensor& result, std::size_t i) {
    // Decrease the pack width for the tail, e.g. 10 outputs use 8 + 2 lanes.
    std::size_t j = 0;
    multiplyColumns<Rows, 16>(a, b, result, i, j);
    multiplyColumns<Rows, 8>(a, b, result, i, j);
    multiplyColumns<Rows, 4>(a, b, result, i, j);
    multiplyColumns<Rows, 2>(a, b, result, i, j);
    if (j < b.cols()) {
        for (std::size_t r = 0; r < Rows; ++r) {
            float sum = 0;
            for (std::size_t k = 0; k < a.cols(); ++k)
                sum += a(i + r, k) * b(k, j);
            result(i + r, j) = sum;
        }
    }
}

void matmulOptimized(const Tensor& a, const Tensor& b, Tensor& result) {
    const auto rows = a.rows();
    if (rows < BlockRows || b.cols() < 4 || result.size() < 1024) {
        for (std::size_t i = 0; i < rows; ++i)
            multiplyBlock<1>(a, b, result, i);
        return;
    }

    const auto blocks = rows / BlockRows;
    std::size_t count = 1;
    constexpr double ParallelWorkThreshold = 128.0 * 128 * 128;
    if (rows >= 16 && result.size() >= ParallelWorkThreshold / a.cols())
        count = std::min<std::size_t>(blocks, std::max(1u, std::thread::hardware_concurrency()));

    auto multiply = [&](std::size_t worker) {
        const auto first = blocks * worker / count;
        const auto last = blocks * (worker + 1) / count;
        for (auto block = first; block < last; ++block)
            multiplyBlock<BlockRows>(a, b, result, block * BlockRows);
    };

    std::vector<std::jthread> workers;
    workers.reserve(count - 1);
    for (std::size_t t = 1; t < count; ++t)
        workers.emplace_back(multiply, t);
    multiply(0);
    for (auto i = blocks * BlockRows; i < rows; ++i)
        multiplyBlock<1>(a, b, result, i);
    // jthreads join before the caller can move the result.
}

} // namespace

Tensor matmul(const Tensor& a, const Tensor& b) {
    if (a.cols() != b.rows())
        throw std::invalid_argument("Incompatible matrix dimensions");
    Tensor output(a.rows(), b.cols());
    if (output.size() && a.cols())
        matmulOptimized(a, b, output);
    return output;
}

} // namespace nn::cpu
