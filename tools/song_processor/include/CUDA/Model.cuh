#pragma once

#include <filesystem>
#include <optional>

#include "CUDA/Linear.cuh"
#include "CUDA/ReLU.cuh"
#include "CUDA/Tensor.cuh"

namespace nn::cuda {

class Model {
public:
  Model();

  [[nodiscard]]
  Tensor forward(const Tensor &input);

  [[nodiscard]]
  Tensor backward(const Tensor &gradient, float learningRate);

  void save(const std::filesystem::path &path) const;

  [[nodiscard]]
  static Model load(const std::filesystem::path &path);

private:
  Model(Linear &&l1, Linear &&l2);

  Linear m_l1;
  ReLU m_relu;
  Linear m_l2;

  // Saved forward activations needed by backward.
  std::optional<Tensor> m_h1;
  std::optional<Tensor> m_h2;
};

} // namespace nn::cuda
