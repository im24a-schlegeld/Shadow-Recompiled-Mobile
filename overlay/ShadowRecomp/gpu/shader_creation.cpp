#include "shader_creation.h"
#include "spirv_buffer_addresses.h"

#include <os/logger.h>
#include <plume_vulkan.h>
#include <cstring>

std::unique_ptr<plume::RenderShader> CreateGameShader(plume::RenderDevice* device,
    const void* data, size_t size, const char* entry, plume::RenderShaderFormat format)
{
    if (format == plume::RenderShaderFormat::SPIRV)
    {
        static const bool needsAddressLowering = [device]
        {
            VkPhysicalDeviceFeatures features{};
            vkGetPhysicalDeviceFeatures(static_cast<plume::VulkanDevice*>(device)->physicalDevice, &features);
            if (!features.shaderInt64)
                LOGN("Vulkan: using 32-bit word pairs for shader buffer addresses");
            return features.shaderInt64 == VK_FALSE;
        }();

        if (needsAddressLowering && size % sizeof(uint32_t) == 0)
        {
            std::vector<uint32_t> source(size / sizeof(uint32_t));
            std::memcpy(source.data(), data, size);
            std::vector<uint32_t> lowered;
            if (!LowerSpirvBufferAddresses(source, lowered))
                LOGF_ERROR("Could not lower 64-bit buffer addresses in a {} byte SPIR-V module", size);
            else if (!lowered.empty())
                return device->createShader(lowered.data(), lowered.size() * sizeof(uint32_t), entry, format);
        }
    }

    return device->createShader(data, size, entry, format);
}
