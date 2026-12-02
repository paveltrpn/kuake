module;

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#include <vulkan/vulkan.h>
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

export module level : bspbuffer;

import : bspfile;
import : readbsp;

import context;
import log;

namespace tire {

// Atlas texture width in texels, one texel holds one 16x16 luxel sample.
constexpr auto d_bspAtlasWidth = uint32_t{ 2048 };

// Luxel grid size in quake world units, one lightmap sample per grid cell.
constexpr auto d_bspLuxelSize = float{ 16.0f };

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
// packed into a 2048-wide RGBA atlas built alongside the vertex stream.
// Faces without a lightmap sample the shared white texel at atlas (0, 0),
// which stays reserved by the shelf packer and is pre-filled with 255.
export struct BspBuffer final {
    explicit BspBuffer( std::shared_ptr<Bsp> bsp ) {
        const auto faceGeometry = bsp->faceGeometry();
        const auto bspFaces = bsp->faces();
        const auto texInfos = bsp->texInfo();
        const auto textures = bsp->textures();
        const auto lightData = bsp->lightData();

        // Per-face lightmap block bookkeeping, index aligned with the face
        // arrays; entries with _lit == false use the shared white texel.
        auto blocks = std::vector<LightmapBlock>{};
        blocks.resize( faceGeometry.size() );

        // Pass one: compute the raw texcoord extents and the 16-unit grid
        // block dimensions of every lightmapped face, then shelf pack the
        // blocks into the fixed width atlas to obtain positions and the
        // total atlas height.
        auto shelfX = uint32_t{ 1 };
        auto shelfY = uint32_t{ 0 };
        auto shelfHeight = uint32_t{ 1 };

        auto atlasHeight = uint32_t{ 1 };

        for ( size_t i{ 0 }; i < faceGeometry.size(); ++i ) {
            const auto& face = faceGeometry[i];

            // Faces skipped by the parser or degenerate faces carry no
            // geometry and no lightmap.
            if ( face._vertices.size() < 3 ) {
                continue;
            }

            const auto& bspFace = bspFaces[i];

            if ( ( bspFace._lightOffset < 0 ) || ( bspFace._styles[0] == 255 ) ) {
                continue;
            }

            const auto& texInfo = texInfos[static_cast<size_t>( face._texInfo )];

            // Sky and liquid surfaces carry no lightmap by contract, they
            // are drawn fullbright through the shared white texel.
            if ( ( texInfo._flags & d_texSpecial ) != 0 ) {
                continue;
            }

            if ( lightData.empty() ) {
                continue;
            }

            const auto& texture = textures[static_cast<size_t>( texInfo._miptex )];

            // Zero guarded texture dimensions, mirrors the divisor choice
            // of the parser so raw texcoords are recovered exactly.
            auto widthDivisor{ 1.0f };
            auto heightDivisor{ 1.0f };
            if ( texture._width != 0 ) {
                widthDivisor = static_cast<float>( texture._width );
            }
            if ( texture._height != 0 ) {
                heightDivisor = static_cast<float>( texture._height );
            }

            auto minS = std::numeric_limits<float>::max();
            auto maxS = std::numeric_limits<float>::lowest();
            auto minT = std::numeric_limits<float>::max();
            auto maxT = std::numeric_limits<float>::lowest();

            for ( const auto& vertex : face._vertices ) {
                const auto rawS = vertex._texCoord[0] * widthDivisor;
                const auto rawT = vertex._texCoord[1] * heightDivisor;

                minS = std::min( minS, rawS );
                maxS = std::max( maxS, rawS );
                minT = std::min( minT, rawT );
                maxT = std::max( maxT, rawT );
            }

            const auto minLuxelS = static_cast<int64_t>( std::floor( minS / d_bspLuxelSize ) );
            const auto maxLuxelS = static_cast<int64_t>( std::ceil( maxS / d_bspLuxelSize ) );
            const auto minLuxelT = static_cast<int64_t>( std::floor( minT / d_bspLuxelSize ) );
            const auto maxLuxelT = static_cast<int64_t>( std::ceil( maxT / d_bspLuxelSize ) );

            auto& block = blocks[i];
            block._lit = true;
            block._smax = static_cast<uint32_t>( maxLuxelS - minLuxelS + 1 );
            block._tmax = static_cast<uint32_t>( maxLuxelT - minLuxelT + 1 );
            block._minsS = static_cast<float>( minLuxelS ) * d_bspLuxelSize;
            block._minsT = static_cast<float>( minLuxelT ) * d_bspLuxelSize;
            block._lightOffset = bspFace._lightOffset;

            // A block wider than the atlas cannot be placed at all, the map
            // data is broken beyond what this renderer accepts.
            if ( block._smax > d_bspAtlasWidth ) {
                log::fatal( "BspBuffer face {} lightmap block width {} exceeds atlas width {}", i, block._smax,
                            d_bspAtlasWidth );
            }

            // Shelf packing: roll over to the next shelf row when the block
            // does not fit the remaining shelf width.
            if ( ( shelfX + block._smax ) > d_bspAtlasWidth ) {
                shelfY += shelfHeight;
                shelfHeight = 0;
                shelfX = 0;
            }

            block._atlasX = shelfX;
            block._atlasY = shelfY;

            shelfX += block._smax;

            if ( block._tmax > shelfHeight ) {
                shelfHeight = block._tmax;
            }

            if ( ( shelfY + shelfHeight ) > atlasHeight ) {
                atlasHeight = shelfY + shelfHeight;
            }
        }

        _atlasWidth = d_bspAtlasWidth;
        _atlasHeight = atlasHeight;

        // Atlas pre-fill with full brightness so the shared white texel at
        // (0, 0) and any unpacked texel sample as fullbright.
        const auto atlasTexelCount = static_cast<size_t>( _atlasWidth ) * static_cast<size_t>( _atlasHeight );

        _atlasPixels.resize( atlasTexelCount * 4, 255 );

        // Pass two: copy the style 0 lightmap samples of every lit face into
        // its atlas block, expanding the single byte brightness samples to
        // RGBA with r = g = b = sample and full alpha.
        for ( size_t i{ 0 }; i < faceGeometry.size(); ++i ) {
            const auto& block = blocks[i];

            if ( !block._lit ) {
                continue;
            }

            const auto sampleCount = static_cast<int64_t>( block._smax ) * static_cast<int64_t>( block._tmax );
            const auto sampleEnd = static_cast<int64_t>( block._lightOffset ) + sampleCount;

            if ( sampleEnd > static_cast<int64_t>( lightData.size() ) ) {
                log::fatal( "BspBuffer face {} lightmap block of {} bytes at offset {} exceeds the lighting lump size {}",
                            i, sampleCount, block._lightOffset, lightData.size() );
            }

            for ( size_t row{ 0 }; row < block._tmax; ++row ) {
                const auto srcBase = static_cast<size_t>( block._lightOffset ) + row * block._smax;
                const auto dstBase =
                    ( ( static_cast<size_t>( block._atlasY ) + row ) * static_cast<size_t>( _atlasWidth ) +
                      static_cast<size_t>( block._atlasX ) ) *
                    4;

                for ( size_t col{ 0 }; col < block._smax; ++col ) {
                    const auto sample = std::to_integer<uint8_t>( lightData[srcBase + col] );

                    _atlasPixels[dstBase + col * 4 + 0] = sample;
                    _atlasPixels[dstBase + col * 4 + 1] = sample;
                    _atlasPixels[dstBase + col * 4 + 2] = sample;
                }
            }
        }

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

            const auto& block = blocks[i];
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

            auto pushVertex = [&vertices, &block, widthDivisor, heightDivisor, this]( const BspVertex& vertex ) -> void {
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

                    const auto lmU = ( static_cast<float>( block._atlasX ) + ( rawS - block._minsS ) / d_bspLuxelSize +
                                       0.5f ) /
                                     static_cast<float>( _atlasWidth );
                    const auto lmV = ( static_cast<float>( block._atlasY ) + ( rawT - block._minsT ) / d_bspLuxelSize +
                                       0.5f ) /
                                     static_cast<float>( _atlasHeight );

                    vertices.push_back( lmU );
                    vertices.push_back( lmV );
                } else {
                    vertices.push_back( 0.5f / static_cast<float>( _atlasWidth ) );
                    vertices.push_back( 0.5f / static_cast<float>( _atlasHeight ) );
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

        _atlasWidth = std::exchange( other._atlasWidth, uint32_t{} );
        _atlasHeight = std::exchange( other._atlasHeight, uint32_t{} );
        _atlasPixels = std::exchange( other._atlasPixels, std::vector<uint8_t>{} );
    }

    auto operator=( const BspBuffer& other ) -> BspBuffer& = delete;

    auto operator=( BspBuffer&& other ) noexcept -> BspBuffer& {
        if ( this != &other ) {
            clean();

            _vertexCount = std::exchange( other._vertexCount, uint32_t{} );

            _deviceBuffer = std::exchange( other._deviceBuffer, VK_NULL_HANDLE );
            _deviceAllocation = std::exchange( other._deviceAllocation, VK_NULL_HANDLE );

            _atlasWidth = std::exchange( other._atlasWidth, uint32_t{} );
            _atlasHeight = std::exchange( other._atlasHeight, uint32_t{} );
            _atlasPixels = std::exchange( other._atlasPixels, std::vector<uint8_t>{} );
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

    [[nodiscard]]
    auto atlasWidth() const -> uint32_t {
        //
        return _atlasWidth;
    }

    [[nodiscard]]
    auto atlasHeight() const -> uint32_t {
        //
        return _atlasHeight;
    }

    // Moves the atlas RGBA bytes out for the node to upload, leaving the
    // buffer side storage empty.
    [[nodiscard]]
    auto takeAtlasPixels() -> std::vector<uint8_t> {
        //
        return std::exchange( _atlasPixels, std::vector<uint8_t>{} );
    }

private:
    // Per-face lightmap block placement inside the shared atlas, index
    // aligned with the parsed face arrays.
    struct LightmapBlock {
        bool _lit{ false };

        uint32_t _atlasX{};
        uint32_t _atlasY{};

        uint32_t _smax{};
        uint32_t _tmax{};

        float _minsS{};
        float _minsT{};

        int32_t _lightOffset{};
    };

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

    uint32_t _atlasWidth{};
    uint32_t _atlasHeight{};
    std::vector<uint8_t> _atlasPixels{};
};

}  // namespace tire
