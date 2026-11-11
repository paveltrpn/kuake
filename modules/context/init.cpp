
module;

#include <format>
#include <optional>
#include <vector>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

module context : init;

import : context;
import log;

namespace tire {

auto Context::memoryRequirements( uint32_t typeFilter, VkMemoryPropertyFlags properties ) const
    -> std::optional<uint32_t> {
    VkPhysicalDeviceMemoryProperties memProperties{};
    vkGetPhysicalDeviceMemoryProperties( _vkDevice->physicalDevice(), &memProperties );

    for ( uint32_t i = 0; i < memProperties.memoryTypeCount; i++ ) {
        if ( ( typeFilter & ( 1 << i ) ) &&
             ( memProperties.memoryTypes[i].propertyFlags & properties ) == properties ) {
            return i;
        }
    }

    log::fatal()( "failed to find suitable memory type!" );

    return std::nullopt;
}

auto Context::findSupportedFormat( const std::vector<VkFormat>& candidates, VkImageTiling tiling,
                                   VkFormatFeatureFlags features ) const -> std::optional<VkFormat> {
    for ( VkFormat format : candidates ) {
        VkFormatProperties props;
        vkGetPhysicalDeviceFormatProperties( _vkDevice->physicalDevice(), format, &props );

        if ( tiling == VK_IMAGE_TILING_LINEAR && ( props.linearTilingFeatures & features ) == features ) {
            return format;
        } else if ( tiling == VK_IMAGE_TILING_OPTIMAL && ( props.optimalTilingFeatures & features ) == features ) {
            return format;
        }
    }

    return std::nullopt;
}

auto Context::initBlockingCommandBuffer() -> void {
    VkFenceCreateInfo fenceInfo{
        //
        .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
    };

    vkCreateFence( device(), &fenceInfo, nullptr, &_blockingCommandFence );

    const VkCommandBufferAllocateInfo allocInfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = commandPool(),
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };

    vkAllocateCommandBuffers( device(), &allocInfo, &_blockingCommandBuffer );
}

}  // namespace tire
