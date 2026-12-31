module;

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <utility>
#include <vector>
#include <ranges>

#include <vulkan/vulkan.h>
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

export module models : mdlbuffer;

import algebra;
import common;
import context;
import log;

import : mdldef;
import : anorms;

namespace tire {

constexpr auto d_mdlDefaultFrameInterval = float{ 0.1f };

// ============================================================================
// ============================== MdlBuffer ===================================
// ============================================================================

// Vulkan vertex buffer for a parsed MDL model.
//
// All animation frames are stored consecutively in ONE device-local buffer as an expanded
// (non-indexed) triangle-list vertex stream, uploaded once at construction.
//
// Frame index == pose index (GROUP frame entries contribute every pose of their _frames list).
//
// VkBuffer
// ┌─────────────┬─────────────┬ ... ┬─────────────┬──────────┐
// │ pos+nrm v0  │ pos+nrm v1  │     │ pos+nrm vN  │  uv      │
// └─────────────┴─────────────┴ ... ┴─────────────┴──────────┘
//   binding 0, offset = i * variantStride           binding 1
//
export struct MdlBuffer final {
    MdlBuffer( const MdlHeader& header, const std::vector<MdlFrame>& frames, const std::vector<MdlTriangle>& triangles,
               const std::vector<MdlTexCoord>& texCoords ) {
        //

        // Count total frames number.
        for ( const auto& frame : frames ) {
            auto interval = d_mdlDefaultFrameInterval;
            if ( !frame._intervals.empty() && std::isfinite( frame._intervals.front() ) &&
                 frame._intervals.front() > 0.0f ) {
                interval = frame._intervals.front();
            }

            _logicalFrames.push_back( LogicalFrameSct{
                ._firstPose = _framesCount,
                ._poseCount = frame._frames.size(),
                ._interval = interval,
            } );
            _framesCount += frame._frames.size();
        }

        _frameVertexCount = header._numTris * 3;
        _frameBytes = _frameVertexCount * 6 * sizeof( float );

        const auto posesSectionSize = _framesCount * _frameBytes;
        const auto uvSectionSize = _frameVertexCount * 2 * sizeof( float );

        const auto totalSize = posesSectionSize + uvSectionSize;

        // Pointer to buffer start position.
        auto stagingMapped = allocate( totalSize );

        fillPosesPart( header, frames, triangles, stagingMapped );

        // Advance buffer mapped pointer to uv data section start.
        stagingMapped = static_cast<char*>( stagingMapped ) + posesSectionSize;

        fillUVPart( header, triangles, texCoords, stagingMapped );

        // Blocking copy to device.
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

        vmaDestroyBuffer( Context::instance().allocator(), _stagingBuffer, _stagingAllocation );

        // TODO: remove it?
        _stagingBuffer = VK_NULL_HANDLE;
        _stagingAllocation = VK_NULL_HANDLE;
    }

    MdlBuffer( const MdlBuffer& other ) = delete;

    MdlBuffer( MdlBuffer&& other ) noexcept {
        _framesCount = std::exchange( other._framesCount, size_t{} );
        _frameVertexCount = std::exchange( other._frameVertexCount, uint32_t{} );
        _frameBytes = std::exchange( other._frameBytes, size_t{} );
        _logicalFrames = std::move( other._logicalFrames );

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
            _logicalFrames = std::move( other._logicalFrames );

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

    auto recordLogicalFrameDrawCmd( const VkCommandBuffer cb, const size_t logicalFrame, const float animTime ) -> void {
        if ( _logicalFrames.empty() ) {
            log::warning( "MdlBuffer has no logical frames" );
            return;
        }

        auto selectedFrame = logicalFrame;
        if ( selectedFrame >= _logicalFrames.size() ) {
            log::warning( "MdlBuffer logical frame {} out of range, {} frames available; using frame 0", logicalFrame,
                          _logicalFrames.size() );
            selectedFrame = 0;
        }

        const auto& frame = _logicalFrames[selectedFrame];
        if ( frame._poseCount == 0 ) {
            log::warning( "MdlBuffer logical frame {} has no poses", selectedFrame );
            return;
        }

        auto poseOffset = size_t{};
        if ( frame._poseCount > 1 ) {
            auto time = static_cast<double>( animTime );
            if ( !std::isfinite( time ) || time < 0.0 ) {
                time = 0.0;
            }

            const auto framePosition = std::floor( time / static_cast<double>( frame._interval ) );
            if ( std::isfinite( framePosition ) ) {
                poseOffset = static_cast<size_t>(
                    std::fmod( framePosition, static_cast<double>( frame._poseCount ) ) );
            }
        }

        recordDrawCmd( cb, frame._firstPose + poseOffset );
    }

    auto recordDrawCmd( const VkCommandBuffer cb, const size_t frameIndex ) -> void {
        if ( frameIndex >= _framesCount ) {
            log::warning( "MdlBuffer frame index {} out of range, {} poses available", frameIndex, _framesCount );
            return;
        }

        const auto buffers = std::array<VkBuffer, 2>{ _deviceBuffer, _deviceBuffer };

        const auto posesSectionSize = _framesCount * _frameBytes;

        const auto offsets = std::array<VkDeviceSize, 2>{
            static_cast<VkDeviceSize>( frameIndex * _frameBytes ),
            static_cast<VkDeviceSize>( posesSectionSize ),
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
    auto allocate( size_t totalSize ) -> void* {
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

        {
            const auto err = vmaCreateBuffer( allocator, &deviceBufferInfo, &deviceAllocInfo, &_deviceBuffer,
                                              &_deviceAllocation, nullptr );
            exception::assert( ( err == VK_SUCCESS ), [err] {
                return std::format( "failed to create device buffer with code {}!", string_VkResult( err ) );
            } );
        }

        return stagingMappedInfo.pMappedData;
    }

    // Per-pose expanded triangle list, pos3 + normal3 per
    // vertex. Normals come from the anorms table, indexed by each pose
    // vertex normal index (see the alias mdl spec).
    auto fillPosesPart( const MdlHeader& header, const std::vector<MdlFrame>& frames,
                        const std::vector<MdlTriangle>& triangles, void* stagingMapped ) -> void {
        //
        const auto numTris = static_cast<size_t>( header._numTris );
        const auto numVerts = static_cast<size_t>( header._numVerts );

        // Flatten all poses of all frames into a single pose list.auto poses = std::vector<MdlSimpleFrame>{};

        auto poses = std::vector<MdlSimpleFrame>{};
        for ( const auto& frame : frames ) {
            for ( const auto& pose : frame._frames ) {
                poses.push_back( pose );
            }
        }

        // Who the fuck thinking that this ranges version of code above
        // is "simpler" and "cleaner"? Go fuck yourself!
        //
        // auto poses = mdl->frames() | std::views::transform( []( const MdlFrame& frame ) -> std::vector<MdlSimpleFrame> {
        //                  //
        //                  return frame._frames;
        //              } ) |
        //              std::views::join | std::ranges::to<std::vector>();

        for ( size_t poseIndex{ 0 }; const auto& pose : poses ) {
            auto poseData = static_cast<char*>( stagingMapped ) + poseIndex * _frameBytes;

            for ( size_t triIndex{ 0 }; triIndex < numTris; ++triIndex ) {
                const auto& triangle = triangles[triIndex];

                auto* vertexData = reinterpret_cast<float*>( poseData + triIndex * 3 * 6 * sizeof( float ) );

                // Unpack the three corners to plain floats.
                for ( size_t corner{ 0 }; corner < 3; ++corner ) {
                    const auto vertexIndex = static_cast<size_t>( triangle._vertex[corner] );

                    exception::assert( vertexIndex < numVerts, [&] {
                        return std::format( "triangle {} corner {} vertex index {} out of range, numVerts is {}",
                                            triIndex, corner, vertexIndex, numVerts );
                    } );

                    const auto& packed = pose._verts[vertexIndex];

                    const auto position =
                        ( algebra::unpackU8( packed._v ) * header._scale ) + header._translate;

                    vertexData[corner * 6 + 0] = position[0];
                    vertexData[corner * 6 + 1] = position[1];
                    vertexData[corner * 6 + 2] = position[2];

                    // Per-vertex normal from the anorms table, selected by the
                    // pose vertex normal index (alias mdl spec). Indices past
                    // the table are out of range - a bug in old modelers that
                    // wrote 255 here - so warn and fall back to a unit z
                    // normal; the fragment shader clamps with max(dot(n, L), 0)
                    // so any fallback direction is safe.
                    const auto normalIndex = static_cast<size_t>( packed._normalIndex );

                    if ( normalIndex >= d_mdlAnorms.size() ) {
                        log::warning(
                            "MdlBuffer triangle {} corner {} normal index {} out of range, anorms table size is {}",
                            triIndex, corner, normalIndex, d_mdlAnorms.size() );

                        vertexData[corner * 6 + 3] = 0.0f;
                        vertexData[corner * 6 + 4] = 0.0f;
                        vertexData[corner * 6 + 5] = 1.0f;
                    } else {
                        const auto& normal = d_mdlAnorms[normalIndex];

                        vertexData[corner * 6 + 3] = normal[0];
                        vertexData[corner * 6 + 4] = normal[1];
                        vertexData[corner * 6 + 5] = normal[2];
                    }
                }
            }

            ++poseIndex;
        }
    }

    // Frame-invariant UVs, written once for all poses.
    auto fillUVPart( const MdlHeader& header, const std::vector<MdlTriangle>& triangles,
                     const std::vector<MdlTexCoord>& texCoords, void* stagingMapped ) -> void {
        const auto numTris = static_cast<size_t>( header._numTris );
        const auto numVerts = static_cast<size_t>( header._numVerts );

        auto* uvData = reinterpret_cast<float*>( stagingMapped );

        for ( size_t triIndex{ 0 }; triIndex < numTris; ++triIndex ) {
            const auto& triangle = triangles[triIndex];

            for ( size_t corner{ 0 }; corner < 3; ++corner ) {
                const auto vertexIndex = static_cast<size_t>( triangle._vertex[corner] );

                exception::assert( vertexIndex < numVerts, [&] {
                    return std::format( "triangle {} corner {} vertex index {} out of range, numVerts is {}", triIndex,
                                        corner, vertexIndex, numVerts );
                } );

                auto texCoord = texCoords[vertexIndex];

                if ( ( triangle._facesFront == 0 ) && ( texCoord._onseam != 0 ) ) {
                    texCoord._s += header._skinWidth / 2;
                }

                uvData[( triIndex * 3 + corner ) * 2 + 0] =
                    ( static_cast<float>( texCoord._s ) + 0.5f ) / static_cast<float>( header._skinWidth );
                uvData[( triIndex * 3 + corner ) * 2 + 1] =
                    ( static_cast<float>( texCoord._t ) + 0.5f ) / static_cast<float>( header._skinHeight );
            }
        }
    }

    auto clean() -> void {
        auto* allocator = Context::instance().allocator();

        vmaDestroyBuffer( allocator, _stagingBuffer, _stagingAllocation );
        vmaDestroyBuffer( allocator, _deviceBuffer, _deviceAllocation );
    }

private:
    struct LogicalFrameSct {
        size_t _firstPose{};
        size_t _poseCount{};
        float _interval{ d_mdlDefaultFrameInterval };
    };

    size_t _framesCount{};
    size_t _frameVertexCount{};
    size_t _frameBytes{};
    std::vector<LogicalFrameSct> _logicalFrames{};

    VkBuffer _stagingBuffer{ VK_NULL_HANDLE };
    VmaAllocation _stagingAllocation{ VK_NULL_HANDLE };

    VkBuffer _deviceBuffer{ VK_NULL_HANDLE };
    VmaAllocation _deviceAllocation{ VK_NULL_HANDLE };
};

}  // namespace tire
