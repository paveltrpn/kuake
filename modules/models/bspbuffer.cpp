module;

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <span>
#include <utility>
#include <vector>

#include <vulkan/vulkan.h>
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

export module models : bspbuffer;

import : bspdef;

import common;
import context;

namespace tire {

// Expanded vertex stride in floats: pos3 + normal3 + uv2 + lmuv2 + texidx.
constexpr auto d_bspVertexFloats = size_t{ 11 };

// ============================================================================
// ============================== BspBuffer ===================================
// ============================================================================

// Vulkan vertex buffer for a parsed Quake 1 BSP model.
//
// All renderable faces in the supplied range are stored in one device-local
// buffer as an expanded (non-indexed) triangle-list vertex stream, uploaded
// once at construction.
//
// The input is a processed face geometry range from Bsp::faceGeometry().
// Flat triangle lists, three consecutive vertices per triangle, with
// lightmap coordinates already baked into each vertex.
// Faces skipped by the parser contribute nothing.
//
// Vertex layout is one interleaved binding of 11 floats per vertex.
//
// pos3 + normal3 + uv2 + lmuv2 + texidx (44 bytes, the texidx tail is a raw
// R32_UINT texture index bit-cast into the float stream).
export struct BspBuffer final {
    explicit BspBuffer( std::span<const BspFaceGeometry> geometry ) {
        auto vertexCount = size_t{ 0 };

        for ( const auto& face : geometry ) {
            vertexCount += face._vertices.size();
        }

        auto vertices = std::vector<float>{};
        vertices.reserve( vertexCount * d_bspVertexFloats );

        for ( const auto& face : geometry ) {
            for ( const auto& vertex : face._vertices ) {
                vertices.push_back( vertex._position[0] );
                vertices.push_back( vertex._position[1] );
                vertices.push_back( vertex._position[2] );

                vertices.push_back( vertex._normal[0] );
                vertices.push_back( vertex._normal[1] );
                vertices.push_back( vertex._normal[2] );

                vertices.push_back( vertex._texCoord[0] );
                vertices.push_back( vertex._texCoord[1] );

                vertices.push_back( vertex._lmCoord[0] );
                vertices.push_back( vertex._lmCoord[1] );

                vertices.push_back( std::bit_cast<float>( vertex._textureIndex ) );
            }
        }

        _vertexCount = static_cast<uint32_t>( vertexCount );

        if ( _vertexCount == 0 ) {
            return;
        }

        upload( vertices );
    }

    BspBuffer( const BspBuffer& other ) = delete;

    BspBuffer( BspBuffer&& other ) noexcept {
        _vertexCount = std::exchange( other._vertexCount, uint32_t{} );

        _deviceBuffer = std::exchange( other._deviceBuffer, VK_NULL_HANDLE );
        _deviceAllocation = std::exchange( other._deviceAllocation, VK_NULL_HANDLE );
    }

    auto operator=( const BspBuffer& other ) -> BspBuffer& = delete;

    auto operator=( BspBuffer&& other ) noexcept -> BspBuffer& {
        if ( this != &other ) {
            clean();

            _vertexCount = std::exchange( other._vertexCount, uint32_t{} );

            _deviceBuffer = std::exchange( other._deviceBuffer, VK_NULL_HANDLE );
            _deviceAllocation = std::exchange( other._deviceAllocation, VK_NULL_HANDLE );
        }

        return *this;
    }

    ~BspBuffer() {
        //
        clean();
    };

    auto recordDrawCmd( const VkCommandBuffer cb ) -> void {
        if ( _vertexCount == 0 ) {
            return;
        }

        const auto buffers = std::array<VkBuffer, 1>{ _deviceBuffer };
        const auto offsets = std::array<VkDeviceSize, 1>{ 0 };

        vkCmdBindVertexBuffers( cb, 0, static_cast<uint32_t>( buffers.size() ), buffers.data(), offsets.data() );

        vkCmdDraw( cb, _vertexCount, 1, 0, 0 );
    }

    [[nodiscard]]
    auto vertexCount() const -> uint32_t {
        //
        return _vertexCount;
    }

private:
    // Staging to device-local upload.
    //
    // A mapped CPU-only staging buffer filled from the vertex vector, one
    // blocking copy scope and an immediate staging teardown.
    auto upload( const std::vector<float>& vertices ) -> void {
        const auto totalSize = vertices.size() * sizeof( float );

        auto* allocator = Context::instance().allocator();

        // Staging buffer, CPU-only and persistently mapped for the fill below.
        const auto stagingBufferInfo = VkBufferCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .pNext = nullptr,
            .size = totalSize,
            .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        };

        const auto stagingAllocInfo = VmaAllocationCreateInfo{
            //
            .flags = VMA_ALLOCATION_CREATE_MAPPED_BIT,
            .usage = VMA_MEMORY_USAGE_CPU_ONLY,
        };

        {
            const auto err = vmaCreateBuffer( allocator, &stagingBufferInfo, &stagingAllocInfo, &_stagingBuffer,
                                              &_stagingAllocation, nullptr );
            exception::assert( ( err == VK_SUCCESS ), [err] {
                return std::format( "failed to create staging buffer with code {}!", string_VkResult( err ) );
            } );
        }

        auto stagingMappedInfo = VmaAllocationInfo{};
        vmaGetAllocationInfo( allocator, _stagingAllocation, &stagingMappedInfo );

        auto* stagingMapped = stagingMappedInfo.pMappedData;

        std::memcpy( stagingMapped, vertices.data(), totalSize );

        // Device-local vertex buffer.
        const auto deviceBufferInfo = VkBufferCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .pNext = nullptr,
            .size = totalSize,
            .usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        };

        const auto deviceAllocInfo = VmaAllocationCreateInfo{
            //
            .usage = VMA_MEMORY_USAGE_GPU_ONLY,
        };

        {
            const auto err = vmaCreateBuffer( allocator, &deviceBufferInfo, &deviceAllocInfo, &_deviceBuffer,
                                              &_deviceAllocation, nullptr );
            exception::assert( ( err == VK_SUCCESS ), [err] {
                return std::format( "failed to create device buffer with code {}!", string_VkResult( err ) );
            } );
        }

        // Blocking copy: the scope waits on its fence before returning, so the
        // data is fully copied when the block exits.
        {
            auto command = Context::instance().blockingCommandScope();
            command.begin();

            const auto region = VkBufferCopy{
                //
                .srcOffset = 0,
                .dstOffset = 0,
                .size = totalSize,
            };

            vkCmdCopyBuffer( command.buffer(), _stagingBuffer, _deviceBuffer, 1, &region );

            command.end();
        }

        vmaDestroyBuffer( allocator, _stagingBuffer, _stagingAllocation );

        _stagingBuffer = VK_NULL_HANDLE;
        _stagingAllocation = VK_NULL_HANDLE;
    }

    auto clean() -> void {
        auto* allocator = Context::instance().allocator();

        vmaDestroyBuffer( allocator, _stagingBuffer, _stagingAllocation );
        vmaDestroyBuffer( allocator, _deviceBuffer, _deviceAllocation );
    }

private:
    uint32_t _vertexCount{};

    VkBuffer _stagingBuffer{ VK_NULL_HANDLE };
    VmaAllocation _stagingAllocation{ VK_NULL_HANDLE };

    VkBuffer _deviceBuffer{ VK_NULL_HANDLE };
    VmaAllocation _deviceAllocation{ VK_NULL_HANDLE };
};

}  // namespace tire
