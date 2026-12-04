module;

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

#include <vulkan/vulkan.h>
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

export module bsp : bspbuffer;

import : bspfile;
import : readbsp;

import context;
import log;

namespace tire {

// Expanded vertex stride in floats: pos3 + normal3 + uv2 + lmuv2.
constexpr auto d_bspVertexFloats = size_t{ 10 };

// ============================================================================
// ============================== BspBuffer ===================================
// ============================================================================

// Vulkan vertex buffer for a parsed Quake 1 BSP map. All renderable faces are
// stored in ONE device-local buffer as an expanded (non-indexed) triangle-list
// vertex stream, uploaded once at construction. Each face vertex fan is
// triangulated as (v0, vi, vi+1); faces with fewer than 3 vertices and faces
// skipped by the parser (missing miptex, trigger or clip textures) contribute
// nothing. Vertex layout is one interleaved binding of 10 floats per vertex:
// pos3 + normal3 + uv2 + lmuv2, where lmuv addresses a face lightmap block
// packed into the 2048-wide RGBA atlas computed by Bsp::lightmapAtlas().
// Faces without a lightmap sample the shared white texel at atlas (0, 0),
// which stays reserved by the shelf packer and is pre-filled with 255.
export struct BspBuffer final {
    explicit BspBuffer( std::shared_ptr<Bsp> bsp, const BspLightmapAtlas& atlas ) {
        // Block placement and atlas dimensions come from Bsp, the atlas
        // pixel bytes are owned by the drawable and are not read here.
        const auto faceGeometry = bsp->faceGeometry();
        const auto texInfos = bsp->texInfo();
        const auto textures = bsp->textures();

        // Pass three: build the expanded triangle list. Per-face lightmap
        // coordinates map each vertex raw texcoord into the face atlas
        // block with a half texel inset; unlit faces sample the center of
        // the shared white texel at (0, 0).
        auto vertexCount = size_t{ 0 };

        for ( const auto& face : faceGeometry ) {
            if ( face._vertices.size() < 3 ) {
                continue;
            }

            vertexCount += ( face._vertices.size() - 2 ) * 3;
        }

        auto vertices = std::vector<float>{};
        vertices.reserve( vertexCount * d_bspVertexFloats );

        for ( size_t i{ 0 }; i < faceGeometry.size(); ++i ) {
            const auto& face = faceGeometry[i];

            if ( face._vertices.size() < 3 ) {
                continue;
            }

            const auto& block = atlas._blocks[i];
            const auto& texInfo = texInfos[static_cast<size_t>( face._texInfo )];
            const auto& texture = textures[static_cast<size_t>( texInfo._miptex )];

            auto widthDivisor{ 1.0f };
            auto heightDivisor{ 1.0f };

            if ( texture._width != 0 ) {
                widthDivisor = static_cast<float>( texture._width );
            }

            if ( texture._height != 0 ) {
                heightDivisor = static_cast<float>( texture._height );
            }

            auto pushVertex = [&vertices, &block, widthDivisor, heightDivisor,
                               &atlas]( const BspVertex& vertex ) -> void {
                vertices.push_back( vertex._position[0] );
                vertices.push_back( vertex._position[1] );
                vertices.push_back( vertex._position[2] );

                vertices.push_back( vertex._normal[0] );
                vertices.push_back( vertex._normal[1] );
                vertices.push_back( vertex._normal[2] );

                vertices.push_back( vertex._texCoord[0] );
                vertices.push_back( vertex._texCoord[1] );

                if ( block._lit ) {
                    const auto rawS = vertex._texCoord[0] * widthDivisor;
                    const auto rawT = vertex._texCoord[1] * heightDivisor;

                    const auto lmU =
                        ( static_cast<float>( block._atlasX ) + ( rawS - block._minsS ) / d_bspLuxelSize + 0.5f ) /
                        static_cast<float>( atlas._width );
                    const auto lmV =
                        ( static_cast<float>( block._atlasY ) + ( rawT - block._minsT ) / d_bspLuxelSize + 0.5f ) /
                        static_cast<float>( atlas._height );

                    vertices.push_back( lmU );
                    vertices.push_back( lmV );
                } else {
                    vertices.push_back( 0.5f / static_cast<float>( atlas._width ) );
                    vertices.push_back( 0.5f / static_cast<float>( atlas._height ) );
                }
            };

            const auto& faceVertices = face._vertices;

            // Fan triangulation: (v0, vi, vi+1) for vi in [1, count - 2].
            for ( size_t fan{ 1 }; ( fan + 1 ) < faceVertices.size(); ++fan ) {
                pushVertex( faceVertices[0] );
                pushVertex( faceVertices[fan] );
                pushVertex( faceVertices[fan + 1] );
            }
        }

        _vertexCount = static_cast<uint32_t>( vertexCount );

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
    // Staging to device-local upload, mirrors the MdlBuffer pattern: a
    // mapped CPU-only staging buffer filled from the vertex vector, one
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

        const auto stagingResult = vmaCreateBuffer( allocator, &stagingBufferInfo, &stagingAllocInfo, &_stagingBuffer,
                                                    &_stagingAllocation, nullptr );

        if ( stagingResult != VK_SUCCESS ) {
            log::fatal( "BspBuffer staging buffer creation failed: {}", string_VkResult( stagingResult ) );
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

        const auto deviceResult = vmaCreateBuffer( allocator, &deviceBufferInfo, &deviceAllocInfo, &_deviceBuffer,
                                                   &_deviceAllocation, nullptr );

        if ( deviceResult != VK_SUCCESS ) {
            log::fatal( "BspBuffer device buffer creation failed: {}", string_VkResult( deviceResult ) );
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
