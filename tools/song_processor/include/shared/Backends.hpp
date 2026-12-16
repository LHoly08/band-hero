#pragma once

#include <concepts>
#include <cstddef>
#include <meta>
#include <ranges>
#include <string>
#include <vector>

#include "CPU/Backend.hpp"

#ifdef SONG_PROCESSOR_ENABLE_CUDA
#include "CUDA/Backend.cuh"
#endif

using Backends = [:[]() consteval -> auto {
  struct BackendFields;

  consteval {
    std::vector<std::meta::info> fields;

    for (auto ns :
         std::meta::members_of(^^nn, std::meta::access_context::current())) {
      if (!std::meta::is_namespace(ns) || !std::meta::has_identifier(ns)) {
        continue;
      }
      for (auto member :
           std::meta::members_of(ns, std::meta::access_context::current())) {
        if (!std::meta::is_type(member) || !std::meta::is_class_type(member) ||
            !std::meta::has_identifier(member)) {
          continue;
        }

        if (std::meta::identifier_of(member) == "Backend") {
          fields.push_back(std::meta::data_member_spec(
              member, {.name = std::meta::identifier_of(ns) |
                               std::views::transform([](char c) static -> char {
                                 return ('a' <= c && c <= 'z') ? c - 'a' + 'A'
                                                               : c;
                               }) |
                               std::ranges::to<std::string>(),
                       .no_unique_address = true}));
        }
      }
    }

    std::meta::define_aggregate(^^BackendFields, fields);
  }

  struct Backends : BackendFields {
    Backends() = delete;
    Backends(const Backends &) = delete;
    Backends(Backends &&) = delete;
  };

  return ^^Backends;
}():];

template <typename B>
concept NeuralNetworkBackend =
    requires(const typename B::Tensor &a, const typename B::Tensor &b,
             typename B::Tensor &output, std::size_t rows, std::size_t cols) {
      typename B::Tensor;

      { B::matmul(a, b) } -> std::same_as<typename B::Tensor>;

      { B::addBias(output, b) } -> std::same_as<void>;

      { B::relu(output) } -> std::same_as<void>;

      { B::makeWeights(rows, cols) } -> std::same_as<typename B::Tensor>;

      { B::zeros(rows, cols) } -> std::same_as<typename B::Tensor>;
    };
