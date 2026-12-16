#pragma once

#include <cstddef>
#include <filesystem>
#include <vector>

#include "CPU/Tensor.hpp"

struct MNIST {
    nn::cpu::Tensor images;
    std::vector<std::size_t> labels;
};

MNIST loadMNIST(const std::filesystem::path& imagesPath, const std::filesystem::path& labelsPath);

nn::cpu::Tensor getBatch(const nn::cpu::Tensor& dataset, std::size_t offset, std::size_t count);

std::vector<std::size_t> getLabels(const std::vector<std::size_t>& labels, std::size_t offset,
                                   std::size_t count);