#pragma once

#include <cstddef>
#include <meta>
#include <ranges>
#include <stdexcept>
#include <utility>
#include <vector>

#include "shared/Dense.hpp"

template <NeuralNetworkBackend Backend> class NeuralNetwork {
private:
  using Tensor = typename Backend::Tensor;
  using Layer = Dense<Backend>;

public:
  void addLayer(std::size_t inputs, std::size_t outputs,
                Activation activation = Activation::None) {
    if (!m_layers.empty() && inputs != m_lastOutputSize) {
      throw std::invalid_argument("Incompatible layer dimensions");
    }

    m_layers.emplace_back(inputs, outputs, activation);
    m_lastOutputSize = outputs;
  }

  [[nodiscard]]
  Tensor forward(const Tensor &input) const {
    if (m_layers.empty()) {
      throw std::logic_error("Network has no layers");
    }

    auto output = m_layers.front().forward(input);

    for (const auto &layer : m_layers | std::views::drop(1)) {
      output = layer.forward(output);
    }

    return output;
  }

private:
  std::vector<Layer> m_layers;
  std::size_t m_lastOutputSize{};
};

template <std::meta::info Type>
using BackendFor = typename[:std::meta::type_of(Type):];

template <std::meta::info Type, typename... Args>
  requires NeuralNetworkBackend<BackendFor<Type>>
static auto makeNeuralNetwork(Args &&...args) {
  return NeuralNetwork<BackendFor<Type>>(std::forward<Args>(args)...);
}
