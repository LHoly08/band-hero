#pragma once

#include <cstddef>
#include <cstdint>

#include "shared/Backends.hpp"

enum class Activation : std::uint8_t {
  None = 0,
  ReLU,
};

template <NeuralNetworkBackend Backend> class Dense {
private:
  using Tensor = typename Backend::Tensor;

public:
  Dense(std::size_t inputs, std::size_t outputs,
        Activation activation = Activation::None)
      : m_weights(Backend::makeWeights(inputs, outputs)),
        m_bias(Backend::zeros(1, outputs)), m_activation(activation) {}

  [[nodiscard]] Tensor forward(const Tensor &input) const {
    auto output = Backend::matmul(input, m_weights);

    Backend::addBias(output, m_bias);

    switch (m_activation) {
    case Activation::ReLU: {
      Backend::relu(output);
      break;
    }
    case Activation::None: {
      break;
    }
    }

    return output;
  }

private:
  Tensor m_weights;
  Tensor m_bias;
  Activation m_activation;
};
