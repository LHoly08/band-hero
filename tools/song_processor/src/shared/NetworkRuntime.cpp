#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>

#include "shared/NetworkRuntime.hpp"
#include "CPU/Backend.hpp"
#include "shared/MNIST.hpp"

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {
namespace fs = std::filesystem;

void* openLibrary(const std::string& name) {
#ifdef _WIN32
    std::wstring path(32768, L'\0');
    auto count = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!count || count >= path.size())
        throw std::runtime_error("Cannot locate executable");
    path.resize(count);
    auto file = fs::path(path).parent_path() / (name + ".dll");
    auto handle = LoadLibraryExW(
        file.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!handle)
        throw std::system_error(GetLastError(), std::system_category(), file.string());
#else
    auto file = fs::read_symlink("/proc/self/exe").parent_path() / (name + ".so");
    auto handle = dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle)
        throw std::runtime_error(dlerror());
#endif
    return handle;
}

void closeLibrary(void* library) {
    if (!library)
        return;
#ifdef _WIN32
    FreeLibrary(static_cast<HMODULE>(library));
#else
    dlclose(library);
#endif
}

template <class T> T symbol(void* library, const char* name) {
#ifdef _WIN32
    return reinterpret_cast<T>(GetProcAddress(static_cast<HMODULE>(library), name));
#else
    return reinterpret_cast<T>(dlsym(library, name));
#endif
}
}

NetworkRuntime::NetworkRuntime(std::string_view backend) {
    if (backend == "cpu")
        return;
    if (backend != "cuda" && backend != "vulkan")
        throw std::invalid_argument("Expected cpu, cuda or vulkan");
    m_library = openLibrary(backend == "cuda" ? "CudaNetwork" : "VulkanNetwork");
    m_dispatch = symbol<DenseFunction>(m_library, "network_dense_v1");
    if (backend == "cuda")
        m_cudaMnist = symbol<MnistFunction>(m_library, "network_mnist_v1");
    if (!m_dispatch || (backend == "cuda" && !m_cudaMnist)) {
        closeLibrary(m_library);
        throw std::runtime_error("Incompatible network plugin (expected ABI v1)");
    }
}

NetworkRuntime::~NetworkRuntime() { closeLibrary(m_library); }

nn::cpu::Tensor NetworkRuntime::dense(const nn::cpu::Tensor& input, const nn::cpu::Tensor& weights,
                                      const nn::cpu::Tensor& bias, bool relu) const {
    if (!input.rows() || !input.cols() || !weights.cols() || input.cols() != weights.rows() ||
        bias.rows() != 1 || bias.cols() != weights.cols())
        throw std::invalid_argument("Invalid dense layer dimensions");
    if (!m_dispatch) {
        auto result = nn::cpu::Backend::matmul(input, weights);
        nn::cpu::Backend::addBias(result, bias);
        if (relu)
            nn::cpu::Backend::relu(result);
        return result;
    }
    if (input.rows() > UINT32_MAX || input.cols() > UINT32_MAX || weights.cols() > UINT32_MAX)
        throw std::length_error("Layer exceeds plugin dimensions");
    nn::cpu::Tensor result(input.rows(), weights.cols());
    DenseRequest request{input.data(),
                         weights.data(),
                         bias.data(),
                         result.data(),
                         static_cast<std::uint32_t>(input.rows()),
                         static_cast<std::uint32_t>(input.cols()),
                         static_cast<std::uint32_t>(weights.cols()),
                         relu};
    char error[512]{};
    if (m_dispatch(&request, error, sizeof(error)))
        throw std::runtime_error(error);
    return result;
}

void NetworkRuntime::mnist(bool train) const {
    if (m_cudaMnist) {
        char error[512]{};
        if (m_cudaMnist(train, error, sizeof(error)))
            throw std::runtime_error(error);
        return;
    }
    if (train)
        throw std::invalid_argument("MNIST training requires --backend cuda");

    // Same checkpoint format as nn::cuda::Model::save. Argmax is unchanged by softmax.
    std::ifstream file("mnist.lhnn", std::ios::binary);
    char magic[4]{};
    std::uint32_t version{};
    file.read(magic, sizeof(magic));
    file.read(reinterpret_cast<char*>(&version), sizeof(version));
    if (!file || std::string_view(magic, 4) != "LHNN" || version != 1)
        throw std::runtime_error("Missing or invalid mnist.lhnn checkpoint");
    const auto w1 = nn::cpu::Tensor::load(file);
    const auto b1 = nn::cpu::Tensor::load(file);
    const auto w2 = nn::cpu::Tensor::load(file);
    const auto b2 = nn::cpu::Tensor::load(file);
    const auto test = loadMNIST("data/t10k-images-idx3-ubyte", "data/t10k-labels-idx1-ubyte");
    if (test.labels.empty())
        throw std::runtime_error("Empty MNIST dataset");
    std::size_t correct{};
    constexpr std::size_t BatchSize = 1024;
    for (std::size_t i = 0; i < test.labels.size(); i += BatchSize) {
        auto input = getBatch(test.images, i, std::min(BatchSize, test.labels.size() - i));
        auto hidden = dense(input, w1, b1, true);
        auto logits = dense(hidden, w2, b2, false);
        for (std::size_t row = 0; row < logits.rows(); ++row) {
            auto start = logits.data() + row * logits.cols();
            auto best = std::max_element(start, start + logits.cols());
            correct += static_cast<std::size_t>(best - start) == test.labels[i + row];
        }
    }
    std::println("Accuracy: {:.2f}%", 100.0 * correct / test.labels.size());
}
