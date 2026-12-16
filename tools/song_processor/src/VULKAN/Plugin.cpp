#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>

#include <vulkan/vulkan.hpp>

#include "shared/NetworkPlugin.hpp"

namespace nn::vlk {
namespace {
constexpr std::uint32_t Shader[] =
#include "DenseShader.inc"
    ;

struct Compute {
    vk::UniqueInstance instance = vk::createInstanceUnique(vk::InstanceCreateInfo{});
    vk::PhysicalDevice physical;
    vk::UniqueDevice device;
    vk::Queue queue;
    vk::UniqueCommandPool pool;
    vk::UniqueDescriptorSetLayout setLayout;
    vk::UniquePipelineLayout layout;
    vk::UniquePipeline pipeline;

    Compute() {
        // Prefer a GPU but allow a software implementation for development.
        std::uint32_t family{};
        for (auto candidate : instance->enumeratePhysicalDevices()) {
            auto families = candidate.getQueueFamilyProperties();
            for (std::uint32_t i = 0; i < families.size(); ++i) {
                if (!(families[i].queueFlags & vk::QueueFlagBits::eCompute))
                    continue;
                physical = candidate;
                family = i;
                break;
            }
            if (physical && physical.getProperties().deviceType != vk::PhysicalDeviceType::eCpu)
                break;
        }
        if (!physical)
            throw std::runtime_error("No Vulkan compute queue available");
        const float priority = 1.0f;
        vk::DeviceQueueCreateInfo queues({}, family, 1, &priority);
        device = physical.createDeviceUnique(vk::DeviceCreateInfo({}, 1, &queues));
        queue = device->getQueue(family, 0);
        pool = device->createCommandPoolUnique(vk::CommandPoolCreateInfo({}, family));

        constexpr auto Stage = vk::ShaderStageFlagBits::eCompute;
        vk::DescriptorSetLayoutBinding binding(0, vk::DescriptorType::eStorageBuffer, 1, Stage);
        setLayout = device->createDescriptorSetLayoutUnique(
            vk::DescriptorSetLayoutCreateInfo({}, 1, &binding));
        vk::PushConstantRange shape(Stage, 0, 4 * sizeof(std::uint32_t));
        layout = device->createPipelineLayoutUnique(
            vk::PipelineLayoutCreateInfo({}, 1, &*setLayout, 1, &shape));
        auto module = device->createShaderModuleUnique(
            vk::ShaderModuleCreateInfo({}, sizeof(Shader), Shader));
        vk::PipelineShaderStageCreateInfo entry({}, Stage, *module, "main");
        pipeline =
            device
                ->createComputePipelineUnique({}, vk::ComputePipelineCreateInfo({}, entry, *layout))
                .value;
    }

    void dense(const DenseRequest& r) {
        const auto limits = physical.getProperties().limits;
        const auto maxFloats = limits.maxStorageBufferRange / sizeof(float);
        const std::uint64_t x = static_cast<std::uint64_t>(r.rows) * r.inputs;
        const std::uint64_t w = static_cast<std::uint64_t>(r.inputs) * r.outputs;
        const std::uint64_t y = static_cast<std::uint64_t>(r.rows) * r.outputs;
        if (x > maxFloats || w > maxFloats || y > maxFloats || x + w + r.outputs + y > maxFloats ||
            (r.outputs + 7) / 8 > limits.maxComputeWorkGroupCount[0] ||
            (r.rows + 7) / 8 > limits.maxComputeWorkGroupCount[1])
            throw std::length_error("Layer exceeds Vulkan limits. Reduce the batch size.");

        // One coherent allocation holds input, weights, bias and output in shader order.
        const auto bytes = (x + w + r.outputs + y) * sizeof(float);
        vk::UniqueDeviceMemory memory;
        auto buffer = device->createBufferUnique(
            vk::BufferCreateInfo({}, bytes, vk::BufferUsageFlagBits::eStorageBuffer));
        auto req = device->getBufferMemoryRequirements(*buffer);
        auto props = physical.getMemoryProperties();
        constexpr auto Flags =
            vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent;
        for (std::uint32_t i = 0; i < props.memoryTypeCount; ++i) {
            if ((req.memoryTypeBits & (1u << i)) &&
                (props.memoryTypes[i].propertyFlags & Flags) == Flags) {
                memory = device->allocateMemoryUnique(vk::MemoryAllocateInfo(req.size, i));
                break;
            }
        }
        if (!memory)
            throw std::runtime_error("No coherent Vulkan storage buffer memory");
        device->bindBufferMemory(*buffer, *memory, 0);
        auto data = static_cast<float*>(device->mapMemory(*memory, 0, bytes));
        std::memcpy(data, r.input, x * sizeof(float));
        std::memcpy(data + x, r.weights, w * sizeof(float));
        std::memcpy(data + x + w, r.bias, r.outputs * sizeof(float));
        device->unmapMemory(*memory);

        constexpr auto Type = vk::DescriptorType::eStorageBuffer;
        vk::DescriptorPoolSize size(Type, 1);
        auto descriptors =
            device->createDescriptorPoolUnique(vk::DescriptorPoolCreateInfo({}, 1, 1, &size));
        auto set = device
                       ->allocateDescriptorSets(
                           vk::DescriptorSetAllocateInfo(*descriptors, 1, &*setLayout))
                       .front();
        vk::DescriptorBufferInfo info(*buffer, 0, bytes);
        vk::WriteDescriptorSet write(set, 0, 0, 1, Type, nullptr, &info);
        device->updateDescriptorSets(write, {});

        auto commands = device->allocateCommandBuffersUnique(
            vk::CommandBufferAllocateInfo(*pool, vk::CommandBufferLevel::ePrimary, 1));
        auto cmd = *commands.front();
        cmd.begin(vk::CommandBufferBeginInfo(vk::CommandBufferUsageFlagBits::eOneTimeSubmit));
        cmd.bindPipeline(vk::PipelineBindPoint::eCompute, *pipeline);
        cmd.bindDescriptorSets(vk::PipelineBindPoint::eCompute, *layout, 0, set, {});
        const std::array shape{r.rows, r.inputs, r.outputs, r.relu};
        cmd.pushConstants(*layout, vk::ShaderStageFlagBits::eCompute, 0, sizeof(shape),
                          shape.data());
        cmd.dispatch((r.outputs + 7) / 8, (r.rows + 7) / 8, 1);
        vk::MemoryBarrier barrier(vk::AccessFlagBits::eShaderWrite, vk::AccessFlagBits::eHostRead);
        cmd.pipelineBarrier(vk::PipelineStageFlagBits::eComputeShader,
                            vk::PipelineStageFlagBits::eHost, {}, barrier, {}, {});
        cmd.end();
        vk::SubmitInfo submit;
        submit.setCommandBuffers(cmd);
        queue.submit(submit);
        queue.waitIdle();
        data = static_cast<float*>(device->mapMemory(*memory, 0, bytes));
        std::memcpy(r.output, data + x + w + r.outputs, y * sizeof(float));
        device->unmapMemory(*memory);
    }
};
}
} // namespace nn::vlk

NETWORK_EXPORT int network_dense_v1(const DenseRequest* r, char* error, std::size_t n) noexcept {
    return runPlugin(error, n, [&] {
        thread_local nn::vlk::Compute compute;
        compute.dense(*r);
    });
}
