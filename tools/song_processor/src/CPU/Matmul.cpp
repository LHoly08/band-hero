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
constexpr std::size_t BlockDepth = 32;
constexpr std::size_t BlockingMinDimension = 512;

struct KRange {
    std::size_t begin;
    std::size_t end;
};

// Reuse each pack from B across independent output rows.
// Specialize the full-depth path so small products avoid partial-sum loads.
template <std::size_t Rows, int Width, bool Blocked>
void multiplyColumns(const Tensor& a, const Tensor& b, Tensor& result, std::size_t i,
                     std::size_t& j, KRange range) {
    if constexpr (!Blocked)
        range = {0, a.cols()};
    using Pack = std::simd::vec<float, Width>;
    constexpr std::size_t PackWidth = Pack::size();
    for (; j + PackWidth <= b.cols(); j += PackWidth) {
        std::array<Pack, Rows> sums;
        if (range.begin == 0) {
            sums.fill(Pack(0.0f));
        } else {
            for (std::size_t r = 0; r < Rows; ++r)
                sums[r] = std::simd::unchecked_load<Pack>(
                    std::span{&result(i + r, j), PackWidth});
        }
        for (std::size_t k = range.begin; k < range.end; ++k) {
            const auto right = std::simd::unchecked_load<Pack>(std::span{&b(k, j), PackWidth});
            for (std::size_t r = 0; r < Rows; ++r)
                sums[r] += Pack(a(i + r, k)) * right;
        }
        for (std::size_t r = 0; r < Rows; ++r)
            std::simd::unchecked_store(sums[r], std::span{&result(i + r, j), PackWidth});
    }
}

template <std::size_t Rows, bool Blocked = false>
void multiplyBlock(const Tensor& a, const Tensor& b, Tensor& result, std::size_t i,
                   KRange range = {}) {
    // Decrease the pack width for the tail, e.g. 10 outputs use 8 + 2 lanes.
    std::size_t j = 0;
    multiplyColumns<Rows, 16, Blocked>(a, b, result, i, j, range);
    multiplyColumns<Rows, 8, Blocked>(a, b, result, i, j, range);
    multiplyColumns<Rows, 4, Blocked>(a, b, result, i, j, range);
    multiplyColumns<Rows, 2, Blocked>(a, b, result, i, j, range);
    if (j < b.cols()) {
        if constexpr (!Blocked)
            range = {0, a.cols()};
        for (std::size_t r = 0; r < Rows; ++r) {
            float sum = range.begin ? result(i + r, j) : 0.0f;
            for (std::size_t k = range.begin; k < range.end; ++k)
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

    const bool blocked = rows >= BlockingMinDimension && a.cols() >= BlockingMinDimension &&
                         b.cols() >= BlockingMinDimension;
    auto multiply = [&](std::size_t worker) {
        const auto first = blocks * worker / count;
        const auto last = blocks * (worker + 1) / count;
        if (!blocked) {
            for (auto block = first; block < last; ++block)
                multiplyBlock<BlockRows>(a, b, result, block * BlockRows);
            return;
        }

        // Reuse a strip of B across this worker's rows before advancing K.
        // Each worker owns its partial sums throughout all strips.
        for (std::size_t begin = 0; begin < a.cols(); begin += BlockDepth) {
            const auto end = std::min(begin + BlockDepth, a.cols());
            for (auto block = first; block < last; ++block)
                multiplyBlock<BlockRows, true>(a, b, result, block * BlockRows, {begin, end});
        }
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
