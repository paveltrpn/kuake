
module;

#include <exception>
#include <print>
#include <vector>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

export module context : depthimage;

import : context;
import log;

// import : commands;

namespace tire {

export struct DepthImage final {
    DepthImage() = delete;

    DepthImage( const Context* context, uint32_t width, uint32_t height );

    DepthImage( const DepthImage& other ) = delete;
    DepthImage( DepthImage&& other ) = delete;

    auto operator=( const DepthImage& other ) -> DepthImage& = delete;
    auto operator=( DepthImage&& other ) -> DepthImage& = delete;

    [[nodiscard]] auto view() const -> VkImageView;

    auto clean() -> void;

    ~DepthImage();

private:
    auto initImage() -> void;

    auto initImageView() -> void;

    auto transferLayoutCmd( VkCommandBuffer buf ) -> void;

    [[nodiscard]] auto findSupportedFormat( const std::vector<VkFormat>& candidates, VkImageTiling tiling,
                                            VkFormatFeatureFlags features ) const -> VkFormat;

private:
    const Context* _context{};

    uint32_t _width{};
    uint32_t _height{};

    VkFormat _format{};

    VkImage _image{};
    VmaAllocation _imageAllocation{};

    VkImageView _imageView{};
};

DepthImage::DepthImage( const Context* context, uint32_t width, uint32_t height )
    : _context{ context }
    , _width{ width }
    , _height{ height }
    , _format{ findSupportedFormat( { VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT },
                                    VK_IMAGE_TILING_OPTIMAL, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT ) } {
    initImage();
    initImageView();

    {
        auto command = _context->blockingCommandScope();

        command.begin();

        transferLayoutCmd( command.buffer() );

        command.end();
    }
}

auto DepthImage::view() const -> VkImageView {
    //
    return _imageView;
}

auto DepthImage::clean() -> void {
    //
    vmaDestroyImage( _context->allocator(), _image, _imageAllocation );
    vkDestroyImageView( _context->device(), _imageView, nullptr );
}

DepthImage::~DepthImage() {
    //
    clean();
};

auto DepthImage::initImage() -> void {
    const auto imageExtent = VkExtent3D{
        //
        .width = _width,
        .height = _height,
        .depth = 1,
    };

    const auto imgCreateInfo = VkImageCreateInfo{
        //
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .flags = 0,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = _format,
        .extent = imageExtent,
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };

    const auto allocCreateInfo = VmaAllocationCreateInfo{
        .flags = 0,
        .usage = VMA_MEMORY_USAGE_GPU_ONLY,
        .requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
    };

    {
        const auto err = vmaCreateImage( _context->allocator(), &imgCreateInfo, &allocCreateInfo, &_image,
                                         &_imageAllocation, nullptr );
        if ( err != VK_SUCCESS ) {
            // NOTE: fatal.
            std::println( "error while creating device image {}", string_VkResult( err ) );
            std::terminate();
        }
    }
}

auto DepthImage::initImageView() -> void {
    const auto subResRange = VkImageSubresourceRange{
        //
        .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
        .baseMipLevel = 0,
        .levelCount = 1,
        .baseArrayLayer = 0,
        .layerCount = 1,
    };

    const auto imageinfo = VkImageViewCreateInfo{
        //
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = _image,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = _format,
        .subresourceRange = subResRange,
    };

    const auto err = vkCreateImageView( _context->device(), &imageinfo, nullptr, &_imageView );
    if ( err != VK_SUCCESS ) {
        // NOTE: fatal.
        std::println( "error while create image view {}", string_VkResult( err ) );
        std::terminate();
    }
}

auto DepthImage::transferLayoutCmd( VkCommandBuffer buf ) -> void {
    auto aspectMask = VkImageAspectFlags{ VK_IMAGE_ASPECT_DEPTH_BIT };

    if ( _format == VK_FORMAT_D32_SFLOAT_S8_UINT || _format == VK_FORMAT_D24_UNORM_S8_UINT ) {
        aspectMask |= VK_IMAGE_ASPECT_STENCIL_BIT;
    }

    const auto range = VkImageSubresourceRange{
        //
        .aspectMask = aspectMask, .baseMipLevel = 0, .levelCount = 1, .baseArrayLayer = 0, .layerCount = 1,
    };

    const auto barrier = VkImageMemoryBarrier{
        //
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = 0,
        .dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = _image,
        .subresourceRange = range,
    };

    vkCmdPipelineBarrier( buf, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, 0, 0,
                          nullptr, 0, nullptr, 1, &barrier );
}

auto DepthImage::findSupportedFormat( const std::vector<VkFormat>& candidates, VkImageTiling tiling,
                                      VkFormatFeatureFlags features ) const -> VkFormat {
    for ( VkFormat format : candidates ) {
        VkFormatProperties props;
        vkGetPhysicalDeviceFormatProperties( _context->physicalDevice(), format, &props );

        if ( tiling == VK_IMAGE_TILING_LINEAR && ( props.linearTilingFeatures & features ) == features ) {
            return format;
        } else if ( tiling == VK_IMAGE_TILING_OPTIMAL && ( props.optimalTilingFeatures & features ) == features ) {
            return format;
        }
    }

    // NOTE: fatal.
    std::println( "Failed to find supported format!" );
    std::terminate();

    // Silence warning
    return {};
}

}  // namespace tire
