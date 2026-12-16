#include <cassert>
#include <cstddef>
#include <random>
#include <stdexcept>

#include "CUDA/Backend.cuh"
#include "CUDA/Linear.cuh"
#include "CUDA/Matmul.cuh"
#include "CUDA/Transpose.cuh"

namespace nn::cuda {

nn::cpu::Tensor makeWeights(std::size_t inputSize, std::size_t outputSize) {
  nn::cpu::Tensor weights{inputSize, outputSize};

  std::mt19937 rng{std::random_device{}()};
  std::normal_distribution<float> dist{0.0f, 0.01f};

  for (std::size_t i = 0; i < inputSize; ++i) {
    for (std::size_t j = 0; j < outputSize; ++j) {
      weights(i, j) = dist(rng);
    }
  }

  return weights;
}

Linear::Linear(std::size_t inputSize, std::size_t outputSize)
    : m_weights(makeWeights(inputSize, outputSize)), m_bias(1, outputSize) {
  CUDA_CHECK(cudaMemset(m_bias.data(), 0, m_bias.sizeBytes()));
}

/* ----- Kernel ----- */

__global__ void addBiasKernel(float *output, const float *bias,
                              const std::size_t rows, const std::size_t cols) {

  const std::size_t col = threadIdx.x + blockIdx.x * blockDim.x;
  const std::size_t row = threadIdx.y + blockIdx.y * blockDim.y;

  if (row >= rows || col >= cols) {
    return;
  }

  output[row * cols + col] += bias[col];
}

__global__ void biasGradKernel(const float *gradient, float *biasGradient,
                               const std::size_t cols, const std::size_t rows) {

  const std::size_t col = threadIdx.x + blockIdx.x * blockDim.x;

  if (col >= cols) {
    return;
  }

  for (std::size_t row{}; row < rows; ++row) {
    biasGradient[col] += gradient[row * cols + col];
  }
}

__global__ void learnWeightsKernel(const float *weightGradient, float *weights,
                                   const float learningRate,
                                   const std::size_t rows,
                                   const std::size_t cols) {

  const std::size_t row = threadIdx.y + blockIdx.y * blockDim.y;
  const std::size_t col = threadIdx.x + blockIdx.x * blockDim.x;

  if (row >= rows || col >= cols) {
    return;
  }

  weights[row * cols + col] -= learningRate * weightGradient[row * cols + col];
}

__global__ void learnBiasKernel(const float *biasGradient, float *bias,
                                const float learningRate,
                                const std::size_t cols) {

  const std::size_t col = threadIdx.x + blockIdx.x * blockDim.x;

  if (col >= cols) {
    return;
  }

  bias[col] -= learningRate * biasGradient[col];
}

/* ----- End of Kernel ----- */

/* ----- Linear ----- */

Tensor Linear::forward(const Tensor &input) {

  m_input = &input;

  Tensor output = matmul(input, m_weights);

  Backend::addBias(output, m_bias);

  return output;
}

Tensor Linear::backward(const Tensor &gradient, float learningRate) {

  assert(m_input != nullptr);

  Tensor inputT = transpose(*m_input);
  Tensor weightsT = transpose(m_weights);

  Tensor weightGradient = matmul(inputT, gradient);

  Tensor inputGradient = matmul(gradient, weightsT);

  Tensor biasGradient{1, gradient.cols()};

  CUDA_CHECK(cudaMemset(biasGradient.data(), 0, biasGradient.sizeBytes()));

  {
    constexpr unsigned int Threads = 256;
    const unsigned int blocks = (gradient.cols() + Threads - 1) / Threads;

    biasGradKernel<<<blocks, Threads>>>(gradient.data(), biasGradient.data(),
                                        gradient.cols(), gradient.rows());

    CUDA_CHECK(cudaGetLastError());
  }
  {
    dim3 threads{16, 16};
    const unsigned int Nrows = (m_weights.rows() + 15) / 16;
    const unsigned int Ncols = (m_weights.cols() + 15) / 16;

    dim3 grid{Ncols, Nrows};
    learnWeightsKernel<<<grid, threads>>>(weightGradient.data(),
                                          m_weights.data(), learningRate,
                                          m_weights.rows(), m_weights.cols());

    CUDA_CHECK(cudaGetLastError());
  }
  {
    constexpr unsigned int Threads = 256;
    const unsigned int blocks = (m_bias.cols() + Threads - 1) / Threads;

    learnBiasKernel<<<blocks, Threads>>>(biasGradient.data(), m_bias.data(),
                                         learningRate, m_bias.cols());

    CUDA_CHECK(cudaGetLastError());
  }

  return inputGradient;
}

Linear::Linear(const nn::cpu::Tensor &weights, const nn::cpu::Tensor &bias)
    : m_weights(weights), m_bias(bias) {
  if (bias.rows() != 1 || bias.cols() != weights.cols()) {
    throw std::runtime_error{"Invalid Linear dimensions"};
  }
}

void Linear::save(std::ostream &out) const {
  nn::cpu::Tensor weights{m_weights};
  nn::cpu::Tensor bias{m_bias};

  weights.save(out);
  bias.save(out);
}

Linear Linear::load(std::istream &in) {
  nn::cpu::Tensor weights = nn::cpu::Tensor::load(in);

  nn::cpu::Tensor bias = nn::cpu::Tensor::load(in);

  return Linear{weights, bias};
}

/* ----- End of Linear ----- */

/* ----- Backend ----- */

void Backend::addBias(Tensor &output, const Tensor &bias) {
  if (output.size() == 0)
    return;
  dim3 threads{16, 16};

  const unsigned int rows = (output.rows() + 15) / 16;
  const unsigned int cols = (output.cols() + 15) / 16;

  dim3 grid{cols, rows};

  addBiasKernel<<<grid, threads>>>(output.data(), bias.data(), output.rows(),
                                   output.cols());

  CUDA_CHECK(cudaGetLastError());
}

Tensor Backend::makeWeights(std::size_t rows, std::size_t cols) {
  return nn::cuda::makeWeights(rows, cols);
}

/* ----- End of Backend ----- */

} // namespace nn::cuda
