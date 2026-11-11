#pragma once

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

#include "context.h"

// import : commands;

namespace tire {

struct DepthImage final {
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

}  // namespace tire
