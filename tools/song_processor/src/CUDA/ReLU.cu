#include <cassert>
#include <cstddef>

#include <cuda/std/functional>

#include "CUDA/Backend.cuh"
#include "CUDA/ReLU.cuh"

namespace nn::cuda {

/* ----- Kernel ----- */

__global__ void reluKernel(const float *input, float *output,
                           const std::size_t size) {

  const std::size_t index = threadIdx.x + blockIdx.x * blockDim.x;

  if (index >= size) {
    return;
  }

  output[index] = ::cuda::std::max(0.0f, input[index]);
}

__global__ void reluBackKernel(const float *gradient, const float *input,
                               float *output, const std::size_t rows,
                               const std::size_t cols) {

  const std::size_t row = threadIdx.y + blockIdx.y * blockDim.y;
  const std::size_t col = threadIdx.x + blockIdx.x * blockDim.x;

  if (row >= rows || col >= cols) {
    return;
  }

  const bool condition = (input[row * cols + col] <= 0.0f);
  output[row * cols + col] = gradient[row * cols + col] * !condition;
}

/* ----- End of Kernel ----- */

/* ----- ReLU ----- */

Tensor ReLU::forward(const Tensor &input) {

  m_input = &input;

  Tensor output{input.rows(), input.cols()};

  constexpr unsigned int Threads = 256;
  const unsigned int blocks = (input.size() + Threads - 1) / Threads;

  reluKernel<<<blocks, Threads>>>(input.data(), output.data(), input.size());

  CUDA_CHECK(cudaGetLastError());

  return output;
}

Tensor ReLU::backward(const Tensor &gradient) const {
  assert(m_input != nullptr);

  Tensor output{gradient.rows(), gradient.cols()};

  dim3 threads{16, 16};
  const unsigned int Nrows = (output.rows() + 15) / 16;
  const unsigned int Ncols = (output.cols() + 15) / 16;

  dim3 grid{Ncols, Nrows};

  reluBackKernel<<<grid, threads>>>(gradient.data(), m_input->data(),
                                    output.data(), output.rows(),
                                    output.cols());

  CUDA_CHECK(cudaGetLastError());

  return output;
}

/* ----- End of ReLU ----- */

/* ----- Backend ----- */

void Backend::relu(Tensor &output) {
  if (output.size() == 0)
    return;
  constexpr unsigned int Threads = 256;
  const unsigned int blocks = (output.size() + Threads - 1) / Threads;
  reluKernel<<<blocks, Threads>>>(output.data(), output.data(), output.size());
  CUDA_CHECK(cudaGetLastError());
}

/* ----- End of Backend ----- */

} // namespace nn::cuda
