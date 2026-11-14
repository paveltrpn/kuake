module;

#include <memory>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

#include <vulkan/vulkan.h>
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

export module mdl : buffer;

import : structs;
import : mdl;

import context;
import log;

namespace tire {

// ============================================================================
// ============================== MdlBuffer ===================================
// ============================================================================

// DEAR AGENT: Deal something with memory layout of this buffer?

// Vulkan vertex buffer for a parsed MDL model. All animation frames are
// stored consecutively in ONE device-local buffer as an expanded
// (non-indexed) triangle-list vertex stream, uploaded once at construction.
// Frame index == pose index (GROUP frame entries contribute every pose of
// their _frames list). Buffer layout mirrors UiGeometryBuffer sectioning:
//   section A (per-pose): pos3 + normal3 interleaved, frameVertexCount
//                         vertices per pose, computed from triangle geometry,
//                         backfaces carry a negated normal;
//   section B (constant): uv per triangle corner, frame-invariant.
export struct MdlBuffer final {
    explicit MdlBuffer( std::shared_ptr<Mdl> mdl ) {
        const auto header = mdl->header();

        const auto numTris = static_cast<size_t>( header._numTris );
        const auto numVerts = static_cast<size_t>( header._numVerts );
        const auto skinWidth = static_cast<float>( header._skinWidth );
        const auto skinHeight = static_cast<float>( header._skinHeight );

        // Flatten all poses of all frames into a single pose list.
        const auto frames = mdl->frames();

        auto poses = std::vector<MdlSimpleFrame>{};

        for ( const auto& frame : frames ) {
            for ( const auto& pose : frame._frames ) {
                poses.push_back( pose );
            }
        }

        const auto poseCount = poses.size();

        const auto triangles = mdl->triangles();
        const auto texCoords = mdl->texCoords();

        _framesCount = poseCount;
        _frameVertexCount = static_cast<uint32_t>( numTris * 3 );

        const auto frameVertexCount = static_cast<size_t>( _frameVertexCount );

        _frameBytes = frameVertexCount * 6 * sizeof( float );
        _framesSectionSize = poseCount * _frameBytes;

        const auto uvSectionSize = frameVertexCount * 2 * sizeof( float );
        const auto totalSize = _framesSectionSize + uvSectionSize;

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
            log::fatal()( "MdlBuffer staging buffer creation failed: {}", string_VkResult( stagingResult ) );
        }

        auto stagingMappedInfo = VmaAllocationInfo{};
        vmaGetAllocationInfo( allocator, _stagingAllocation, &stagingMappedInfo );

        auto* stagingMapped = stagingMappedInfo.pMappedData;

        // Device-local buffer holding both sections.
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
            log::fatal()( "MdlBuffer device buffer creation failed: {}", string_VkResult( deviceResult ) );
        }

        // Section A: per-pose expanded triangle list, pos3 + normal3 per
        // vertex. Normals come from the pose geometry itself, not from the
        // anorms table; backfaces are stored with reversed winding.
        for ( size_t poseIndex{ 0 }; poseIndex < poseCount; ++poseIndex ) {
            const auto& pose = poses[poseIndex];

            // DEAR AGENT: Why so complicated buffer memory layout? Maybe simplify somehow?
            // Also - very strange code - it wierd pointer arothmetic with cast... arghhhh, very wierd,
            // make it more human readble sometime later.
            auto* poseData = static_cast<char*>( stagingMapped ) + poseIndex * _frameBytes;

            for ( size_t triIndex{ 0 }; triIndex < numTris; ++triIndex ) {
                const auto& triangle = triangles[triIndex];

                // DEAR AGENT: Why so complicated buffer memory layout? May be simplify somehow?
                auto* vertexData = reinterpret_cast<float*>( poseData + triIndex * 3 * 6 * sizeof( float ) );

                // Unpack the three corners to plain floats.
                for ( size_t corner{ 0 }; corner < 3; ++corner ) {
                    const auto vertexIndex = static_cast<size_t>( triangle._vertex[corner] );

                    if ( vertexIndex >= numVerts ) {
                        log::fatal()( "MdlBuffer triangle {} corner {} vertex index {} out of range, numVerts is {}",
                                      triIndex, corner, vertexIndex, numVerts );
                    }

                    const auto& packed = pose._verts[vertexIndex];

                    vertexData[corner * 6 + 0] =
                        header._scale[0] * static_cast<float>( packed._v[0] ) + header._translate[0];
                    vertexData[corner * 6 + 1] =
                        header._scale[1] * static_cast<float>( packed._v[1] ) + header._translate[1];
                    vertexData[corner * 6 + 2] =
                        header._scale[2] * static_cast<float>( packed._v[2] ) + header._translate[2];
                }

                // Geometric normal of this triangle in this pose:
                // n = normalize(cross(v1 - v0, v2 - v0)), negated for
                // backfaces. Degenerate triangles keep a zero normal.
                const auto edge1X = vertexData[6] - vertexData[0];
                const auto edge1Y = vertexData[7] - vertexData[1];
                const auto edge1Z = vertexData[8] - vertexData[2];

                const auto edge2X = vertexData[12] - vertexData[0];
                const auto edge2Y = vertexData[13] - vertexData[1];
                const auto edge2Z = vertexData[14] - vertexData[2];

                auto normalX = edge1Y * edge2Z - edge1Z * edge2Y;
                auto normalY = edge1Z * edge2X - edge1X * edge2Z;
                auto normalZ = edge1X * edge2Y - edge1Y * edge2X;

                if ( triangle._facesFront == 0 ) {
                    normalX = -normalX;
                    normalY = -normalY;
                    normalZ = -normalZ;
                }

                const auto normalLength = std::sqrt( normalX * normalX + normalY * normalY + normalZ * normalZ );

                if ( normalLength > std::numeric_limits<float>::epsilon() ) {
                    normalX /= normalLength;
                    normalY /= normalLength;
                    normalZ /= normalLength;
                }

                vertexData[3] = normalX;
                vertexData[4] = normalY;
                vertexData[5] = normalZ;
                vertexData[9] = normalX;
                vertexData[10] = normalY;
                vertexData[11] = normalZ;
                vertexData[15] = normalX;
                vertexData[16] = normalY;
                vertexData[17] = normalZ;
            }
        }

        // Section B: frame-invariant UVs, written once for all poses.
        auto* uvData = reinterpret_cast<float*>( static_cast<char*>( stagingMapped ) + _framesSectionSize );

        for ( size_t triIndex{ 0 }; triIndex < numTris; ++triIndex ) {
            const auto& triangle = triangles[triIndex];

            for ( size_t corner{ 0 }; corner < 3; ++corner ) {
                const auto vertexIndex = static_cast<size_t>( triangle._vertex[corner] );

                if ( vertexIndex >= numVerts ) {
                    log::fatal()( "MdlBuffer triangle {} corner {} vertex index {} out of range, numVerts is {}",
                                  triIndex, corner, vertexIndex, numVerts );
                }

                const auto& texCoord = texCoords[vertexIndex];

                auto s = texCoord._s;

                if ( ( triangle._facesFront == 0 ) && ( texCoord._onseam != 0 ) ) {
                    s += header._skinWidth / 2;
                }

                uvData[( triIndex * 3 + corner ) * 2 + 0] = ( static_cast<float>( s ) + 0.5f ) / skinWidth;
                uvData[( triIndex * 3 + corner ) * 2 + 1] = ( static_cast<float>( texCoord._t ) + 0.5f ) / skinHeight;
            }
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

    MdlBuffer( const MdlBuffer& other ) = delete;

    MdlBuffer( MdlBuffer&& other ) noexcept {
        _framesCount = std::exchange( other._framesCount, size_t{} );
        _frameVertexCount = std::exchange( other._frameVertexCount, uint32_t{} );
        _frameBytes = std::exchange( other._frameBytes, size_t{} );
        _framesSectionSize = std::exchange( other._framesSectionSize, size_t{} );

        _stagingBuffer = std::exchange( other._stagingBuffer, VK_NULL_HANDLE );
        _stagingAllocation = std::exchange( other._stagingAllocation, VK_NULL_HANDLE );

        _deviceBuffer = std::exchange( other._deviceBuffer, VK_NULL_HANDLE );
        _deviceAllocation = std::exchange( other._deviceAllocation, VK_NULL_HANDLE );
    }

    auto operator=( const MdlBuffer& other ) -> MdlBuffer& = delete;

    auto operator=( MdlBuffer&& other ) noexcept -> MdlBuffer& {
        if ( this != &other ) {
            clean();

            _framesCount = std::exchange( other._framesCount, size_t{} );
            _frameVertexCount = std::exchange( other._frameVertexCount, uint32_t{} );
            _frameBytes = std::exchange( other._frameBytes, size_t{} );
            _framesSectionSize = std::exchange( other._framesSectionSize, size_t{} );

            _stagingBuffer = std::exchange( other._stagingBuffer, VK_NULL_HANDLE );
            _stagingAllocation = std::exchange( other._stagingAllocation, VK_NULL_HANDLE );

            _deviceBuffer = std::exchange( other._deviceBuffer, VK_NULL_HANDLE );
            _deviceAllocation = std::exchange( other._deviceAllocation, VK_NULL_HANDLE );
        }

        return *this;
    }

    ~MdlBuffer() {
        //
        clean();
    };

    auto recordDrawCmd( const VkCommandBuffer cb, const size_t frameIndex ) -> void {
        if ( frameIndex >= _framesCount ) {
            log::warning()( "MdlBuffer frame index {} out of range, {} poses available", frameIndex, _framesCount );
            return;
        }

        const auto buffers = std::array<VkBuffer, 2>{ _deviceBuffer, _deviceBuffer };
        const auto offsets = std::array<VkDeviceSize, 2>{
            static_cast<VkDeviceSize>( frameIndex * _frameBytes ),
            static_cast<VkDeviceSize>( _framesSectionSize ),
        };

        vkCmdBindVertexBuffers( cb, 0, static_cast<uint32_t>( buffers.size() ), buffers.data(), offsets.data() );

        vkCmdDraw( cb, _frameVertexCount, 1, 0, 0 );
    }

    [[nodiscard]]
    auto framesCount() const -> size_t {
        //
        return _framesCount;
    }

    [[nodiscard]]
    auto frameVertexCount() const -> uint32_t {
        //
        return _frameVertexCount;
    }

    [[nodiscard]]
    auto deviceBuffer() const -> VkBuffer {
        //
        return _deviceBuffer;
    }

private:
    auto clean() -> void {
        auto* allocator = Context::instance().allocator();

        vmaDestroyBuffer( allocator, _stagingBuffer, _stagingAllocation );
        vmaDestroyBuffer( allocator, _deviceBuffer, _deviceAllocation );
    }

private:
    size_t _framesCount{};
    uint32_t _frameVertexCount{};
    size_t _frameBytes{};
    size_t _framesSectionSize{};

    VkBuffer _stagingBuffer{ VK_NULL_HANDLE };
    VmaAllocation _stagingAllocation{ VK_NULL_HANDLE };

    VkBuffer _deviceBuffer{ VK_NULL_HANDLE };
    VmaAllocation _deviceAllocation{ VK_NULL_HANDLE };
};

}  // namespace tire
