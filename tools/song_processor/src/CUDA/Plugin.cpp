#include <cstddef>
#include <stdexcept>

#include "shared/NetworkPlugin.hpp"
#include "CUDA/Backend.cuh"
#include "CUDA/MnistCommands.hpp"

namespace {
void requireDevice() {
    int count{};
    const auto status = cudaGetDeviceCount(&count);
    if (status != cudaSuccess)
        throw std::runtime_error(cudaGetErrorString(status));
    if (!count)
        throw std::runtime_error("No CUDA device available");
}

nn::cuda::Tensor upload(const float* source, std::size_t rows, std::size_t cols) {
    nn::cuda::Tensor result(rows, cols);
    CUDA_CHECK(cudaMemcpy(result.data(), source, result.sizeBytes(), cudaMemcpyHostToDevice));
    return result;
}
}

NETWORK_EXPORT int network_dense_v1(const DenseRequest* r, char* error, std::size_t n) noexcept {
    return runPlugin(error, n, [&] {
        requireDevice();
        auto x = upload(r->input, r->rows, r->inputs);
        auto w = upload(r->weights, r->inputs, r->outputs);
        auto b = upload(r->bias, 1, r->outputs);
        auto output = nn::cuda::Backend::matmul(x, w);
        nn::cuda::Backend::addBias(output, b);
        if (r->relu)
            nn::cuda::Backend::relu(output);
        CUDA_CHECK(
            cudaMemcpy(r->output, output.data(), output.sizeBytes(), cudaMemcpyDeviceToHost));
    });
}

NETWORK_EXPORT int network_mnist_v1(int train, char* error, std::size_t n) noexcept {
    return runPlugin(error, n, [&] {
        requireDevice();
        if (train)
            nn::cuda::trainMnist();
        else
            nn::cuda::testMnist();
    });
}
