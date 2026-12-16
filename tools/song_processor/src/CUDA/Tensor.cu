#include "CPU/Tensor.hpp"
#include "CUDA/Tensor.cuh"
#include "CUDA/CudaCheck.cuh"

namespace nn::cpu {

Tensor::Tensor(const nn::cuda::Tensor& tensor) : Tensor(tensor.rows(), tensor.cols()) {
    CUDA_CHECK(cudaMemcpy(m_data.data(), tensor.data(), sizeBytes(), cudaMemcpyDeviceToHost));
}

} // namespace nn::cpu
