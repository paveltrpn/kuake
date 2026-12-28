module;

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <format>
#include <memory>
#include <print>
#include <utility>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

export module models : bsptextureimage;

import : bspdef;
import : bsplumps;
import common;
import context;
import fileres;

namespace tire {

// RGBA bytes per texel, QuakeImage expands every mip level to this format.
constexpr auto d_bytesPerTexel = uint32_t{ 4 };

// ============================================================================
// ============================ BspTextureImage ===============================
// ============================================================================

export struct BspTextureImage final {
    BspTextureImage() = delete;
    BspTextureImage( const BspTextureImage& other ) = delete;

    BspTextureImage( BspTextureImage&& other ) noexcept
        : _palette{ std::move( other._palette ) }
        , _mipLevels{ other._mipLevels }
        , _imageFormat{ other._imageFormat }
        , _imageExtent{ other._imageExtent } {
        //

        _buffer = std::exchange( other._buffer, VK_NULL_HANDLE );

        _bufferAllocation = std::exchange( other._bufferAllocation, VK_NULL_HANDLE );

        _image = std::exchange( other._image, VK_NULL_HANDLE );
        _imageAllocation = std::exchange( other._imageAllocation, VK_NULL_HANDLE );

        _imageView = std::exchange( other._imageView, VK_NULL_HANDLE );
    }

    BspTextureImage( const BspTexture& texture, std::shared_ptr<Palette> palette )
        : _palette{ std::move( palette ) }
        , _mipLevels{ static_cast<uint32_t>( d_mipLevels ) }
        , _imageFormat{ VK_FORMAT_R8G8B8A8_SRGB } {
        //

        _imageExtent = VkExtent3D{
            //
            .width = texture._width,
            .height = texture._height,
            .depth = 1,
        };

        const auto stagingSize = computeStagingSize( texture );

        initBuffer( stagingSize );
        fillBuffer( texture );

        initImage();
        initImageView();

        {
            auto command = Context::instance().blockingCommandScope();
            command.begin();

            transferLayoutCmd( command.buffer() );

            command.end();
        }
    }

    auto operator=( const BspTextureImage& other ) -> BspTextureImage& = delete;

    auto operator=( BspTextureImage&& other ) noexcept -> BspTextureImage& {
        if ( this != &other ) {
            clean();

            _palette = std::move( other._palette );
            _mipLevels = other._mipLevels;
            _imageFormat = other._imageFormat;
            _imageExtent = other._imageExtent;

            _buffer = std::exchange( other._buffer, VK_NULL_HANDLE );
            _bufferAllocation = std::exchange( other._bufferAllocation, VK_NULL_HANDLE );

            _image = std::exchange( other._image, VK_NULL_HANDLE );
            _imageAllocation = std::exchange( other._imageAllocation, VK_NULL_HANDLE );

            _imageView = std::exchange( other._imageView, VK_NULL_HANDLE );
        }

        return *this;
    }

    [[nodiscard]]
    auto view() const -> VkImageView {
        //
        return _imageView;
    }

    ~BspTextureImage() {
        //
        clean();
    };

    auto clean() -> void {
        auto* allocator = Context::instance().allocator();
        auto device = Context::instance().device();

        vmaDestroyImage( allocator, _image, _imageAllocation );
        vmaDestroyBuffer( allocator, _buffer, _bufferAllocation );
        vkDestroyImageView( device, _imageView, nullptr );
    }

private:
    // Total staging byte count, every mip level expanded to RGBA.
    [[nodiscard]]
    auto computeStagingSize( const BspTexture& texture ) const -> VkDeviceSize {
        auto size = VkDeviceSize{ 0 };

        for ( size_t i{ 0 }; i < static_cast<size_t>( _mipLevels ); ++i ) {
            const auto levelWidth = std::max( texture._width >> i, 1u );
            const auto levelHeight = std::max( texture._height >> i, 1u );

            size += static_cast<VkDeviceSize>( levelWidth ) * static_cast<VkDeviceSize>( levelHeight ) *
                    static_cast<VkDeviceSize>( d_bytesPerTexel );
        }

        return size;
    }

    auto initBuffer( VkDeviceSize size ) -> void {
        const auto bufferInfo = VkBufferCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .pNext = nullptr,
            .size = size,
            .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        };

        const auto vmaallocInfo = VmaAllocationCreateInfo{
            //
            .usage = VMA_MEMORY_USAGE_CPU_ONLY,
        };

        {
            const auto err = vmaCreateBuffer( Context::instance().allocator(), &bufferInfo, &vmaallocInfo, &_buffer,
                                              &_bufferAllocation, nullptr );
            // NOTE: fatal.
            exception::assert( ( err == VK_SUCCESS ), [&]{ return std::format( "failed to create staging buffer with code {}!",
                                                                               string_VkResult( err ) ); } );
        }
    }

    // Expands every mip level through QuakeImage and copies the RGBA bytes into
    // the staging buffer, one level after another at a running offset.
    auto fillBuffer( const BspTexture& texture ) -> void {
        void* mappedPtr{};
        {
            const auto err = vmaMapMemory( Context::instance().allocator(), _bufferAllocation, &mappedPtr );
            exception::assert( ( err == VK_SUCCESS ), [&]{ return std::format( "failed to map staging buffer memory with code {}!",
                                                                               string_VkResult( err ) ); } );
        }

        auto offset = VkDeviceSize{ 0 };

        for ( size_t i{ 0 }; i < static_cast<size_t>( _mipLevels ); ++i ) {
            const auto levelWidth = std::max( texture._width >> i, 1u );
            const auto levelHeight = std::max( texture._height >> i, 1u );

            auto levelImage = QuakeImage{ static_cast<int32_t>( levelWidth ), static_cast<int32_t>( levelHeight ),
                                      texture._pixels[i], _palette, texture._masked };

            const auto levelSize = static_cast<VkDeviceSize>( levelWidth ) * static_cast<VkDeviceSize>( levelHeight ) *
                                   static_cast<VkDeviceSize>( d_bytesPerTexel );

            std::memcpy( static_cast<std::byte*>( mappedPtr ) + offset, levelImage.data(), levelSize );

            offset += levelSize;
        }

        vmaUnmapMemory( Context::instance().allocator(), _bufferAllocation );
    }

    auto initImage() -> void {
        const auto imgCreateInfo = VkImageCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
            .flags = 0,  // Optional
            .imageType = VK_IMAGE_TYPE_2D,
            .format = _imageFormat,
            .extent = _imageExtent,
            .mipLevels = _mipLevels,
            .arrayLayers = 1,
            .samples = VK_SAMPLE_COUNT_1_BIT,
            .tiling = VK_IMAGE_TILING_OPTIMAL,
            .usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
            .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        };

        const auto allocCreateInfo = VmaAllocationCreateInfo{
            .flags = 0,
            .usage = VMA_MEMORY_USAGE_GPU_ONLY,
            .requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
        };

        {
            const auto err = vmaCreateImage( Context::instance().allocator(), &imgCreateInfo, &allocCreateInfo, &_image,
                                             &_imageAllocation, nullptr );
            exception::assert( ( err == VK_SUCCESS ), [&]{ return std::format( "failed to create device image with code {}!",
                                                                               string_VkResult( err ) ); } );
        }
    }

    // Barriers the image into the transfer-receive layout, copies the staging
    // buffer into all mip levels at once and barriers it into the shader-read
    // layout, no blits, the file mip chain is uploaded as-is.
    auto transferLayoutCmd( VkCommandBuffer cBuf ) -> void {
        const auto range = VkImageSubresourceRange{
            //
            .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
            .baseMipLevel = 0,
            .levelCount = _mipLevels,
            .baseArrayLayer = 0,
            .layerCount = 1,
        };

        const auto imageTransferBarrier = VkImageMemoryBarrier{
            //
            .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .srcAccessMask = 0,
            .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
            .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
            .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            .image = _image,
            .subresourceRange = range,
        };

        // Barrier the image into the transfer-receive layout.
        vkCmdPipelineBarrier( cBuf, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                              nullptr, 1, &imageTransferBarrier );

        auto copyRegions = std::array<VkBufferImageCopy, d_mipLevels>{};
        auto offset = VkDeviceSize{ 0 };

        for ( size_t i{ 0 }; i < static_cast<size_t>( _mipLevels ); ++i ) {
            const auto levelWidth = std::max( _imageExtent.width >> i, 1u );
            const auto levelHeight = std::max( _imageExtent.height >> i, 1u );

            const auto imageSubresource = VkImageSubresourceLayers{
                //
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .mipLevel = static_cast<uint32_t>( i ),
                .baseArrayLayer = 0,
                .layerCount = 1,
            };

            copyRegions[i] = VkBufferImageCopy{
                //
                .bufferOffset = offset,
                .bufferRowLength = 0,
                .bufferImageHeight = 0,
                .imageSubresource = imageSubresource,
                .imageExtent = VkExtent3D{ .width = levelWidth, .height = levelHeight, .depth = 1 },
            };

            offset += static_cast<VkDeviceSize>( levelWidth ) * static_cast<VkDeviceSize>( levelHeight ) *
                      static_cast<VkDeviceSize>( d_bytesPerTexel );
        }

        // Copy the staging buffer into all mip levels.
        vkCmdCopyBufferToImage( cBuf, _buffer, _image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                static_cast<uint32_t>( copyRegions.size() ), copyRegions.data() );

        const auto imageShaderBarrier = VkImageMemoryBarrier{
            //
            .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
            .dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
            .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            .newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            .image = _image,
            .subresourceRange = range,
        };

        // Barrier the image into the shader-read layout.
        vkCmdPipelineBarrier( cBuf, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0,
                              nullptr, 0, nullptr, 1, &imageShaderBarrier );
    }

    auto initImageView() -> void {
        const auto subResRange = VkImageSubresourceRange{
            .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
            .baseMipLevel = 0,
            .levelCount = _mipLevels,
            .baseArrayLayer = 0,
            .layerCount = 1,
        };

        const auto imageinfo = VkImageViewCreateInfo{
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = _image,
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = _imageFormat,
            .components = { VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_G, VK_COMPONENT_SWIZZLE_B,
                            VK_COMPONENT_SWIZZLE_A },
            .subresourceRange = subResRange,
        };

        {
            const auto err = vkCreateImageView( Context::instance().device(), &imageinfo, nullptr, &_imageView );
            // NOTE: fatal.
            exception::assert( ( err == VK_SUCCESS ), [&]{ return std::format( "failed to create image view with code {}!",
                                                                               string_VkResult( err ) ); } );
        }
    }

private:
    std::shared_ptr<Palette> _palette{};

    uint32_t _mipLevels{ d_mipLevels };

    VkFormat _imageFormat{};
    VkExtent3D _imageExtent{};

    VkBuffer _buffer{ VK_NULL_HANDLE };
    VmaAllocation _bufferAllocation{ VK_NULL_HANDLE };

    VkImage _image{ VK_NULL_HANDLE };
    VmaAllocation _imageAllocation{ VK_NULL_HANDLE };

    VkImageView _imageView{};
};

}  // namespace tire
