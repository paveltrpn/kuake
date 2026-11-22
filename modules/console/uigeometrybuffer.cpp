module;

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>

#include <vulkan/vulkan.h>
#include "vulkan/vulkan_core.h"
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

export module console : uigeometrybuffer;

import context;
import log;

import : label;
import : billboard;

namespace tire {

template <typename T>
concept UiGeometrySource = std::same_as<T, Label> || std::same_as<T, Billboard>;

// ============================================================================
// =================== UiGeometryBuffer =======================================
// ============================================================================

export struct UiGeometryBuffer final {
private:
    static constexpr int VERTICIES_PER_QUAD{ 6 };

public:
    explicit UiGeometryBuffer( size_t quadsCount )
        : _quadsCapacity{ quadsCount }
        , _verticesSectionSize{ quadsCount * VERTICIES_PER_QUAD * 3 * sizeof( float ) }
        , _texcrdsSectionSize{ quadsCount * VERTICIES_PER_QUAD * 2 * sizeof( float ) } {
        auto* allocator = Context::instance().allocator();

        const auto colorsSectionSize = _quadsCapacity * VERTICIES_PER_QUAD * 4 * sizeof( float );
        const auto totalSize = _verticesSectionSize + _texcrdsSectionSize + colorsSectionSize;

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
            log::fatal()( "UiGeometryBuffer staging buffer creation failed: {}", string_VkResult( stagingResult ) );
        }

        auto stagingMappedInfo = VmaAllocationInfo{};
        vmaGetAllocationInfo( allocator, _stagingAllocation, &stagingMappedInfo );
        _stagingMapped = stagingMappedInfo.pMappedData;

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
            log::fatal()( "UiGeometryBuffer device buffer creation failed: {}", string_VkResult( deviceResult ) );
        }
    }

    UiGeometryBuffer( const UiGeometryBuffer& other ) = delete;

    UiGeometryBuffer( UiGeometryBuffer&& other ) noexcept {
        _quadsCapacity = std::exchange( other._quadsCapacity, size_t{} );
        _verticesCount = std::exchange( other._verticesCount, uint32_t{} );

        _stagingBuffer = std::exchange( other._stagingBuffer, VK_NULL_HANDLE );
        _stagingAllocation = std::exchange( other._stagingAllocation, VK_NULL_HANDLE );
        _stagingMapped = std::exchange( other._stagingMapped, nullptr );

        _deviceBuffer = std::exchange( other._deviceBuffer, VK_NULL_HANDLE );
        _deviceAllocation = std::exchange( other._deviceAllocation, VK_NULL_HANDLE );

        _verticesSectionSize = std::exchange( other._verticesSectionSize, size_t{} );
        _texcrdsSectionSize = std::exchange( other._texcrdsSectionSize, size_t{} );
    }

    auto operator=( const UiGeometryBuffer& other ) -> UiGeometryBuffer& = delete;

    auto operator=( UiGeometryBuffer&& other ) noexcept -> UiGeometryBuffer& {
        if ( this != &other ) {
            clean();

            _quadsCapacity = std::exchange( other._quadsCapacity, size_t{} );
            _verticesCount = std::exchange( other._verticesCount, uint32_t{} );

            _stagingBuffer = std::exchange( other._stagingBuffer, VK_NULL_HANDLE );
            _stagingAllocation = std::exchange( other._stagingAllocation, VK_NULL_HANDLE );
            _stagingMapped = std::exchange( other._stagingMapped, nullptr );

            _deviceBuffer = std::exchange( other._deviceBuffer, VK_NULL_HANDLE );
            _deviceAllocation = std::exchange( other._deviceAllocation, VK_NULL_HANDLE );

            _verticesSectionSize = std::exchange( other._verticesSectionSize, size_t{} );
            _texcrdsSectionSize = std::exchange( other._texcrdsSectionSize, size_t{} );
        }

        return *this;
    }

    ~UiGeometryBuffer() {
        //
        clean();
    };

    template <UiGeometrySource T>
    auto updateGeometry( const T& item, VkCommandBuffer cb ) -> void {
        const auto maxVerticesCount = _quadsCapacity * VERTICIES_PER_QUAD;
        const auto itemVerticesCount = item.lettersCount() * VERTICIES_PER_QUAD;

        if ( _verticesCount + itemVerticesCount > maxVerticesCount ) {
            log::fatal()( "UiGeometryBuffer overflow: vertices {}, incoming vertices {}, max vertices {}",
                          _verticesCount, itemVerticesCount, maxVerticesCount );
        }

        const auto vOffset = _verticesCount * 3 * sizeof( float );
        const auto tOffset = _verticesSectionSize + _verticesCount * 2 * sizeof( float );
        const auto cOffset = _verticesSectionSize + _texcrdsSectionSize + _verticesCount * 4 * sizeof( float );

        const auto vDataPtr = reinterpret_cast<const void*>( item.verteciesData() );
        std::memcpy( static_cast<char*>( _stagingMapped ) + vOffset, vDataPtr, item.bufferVerticesSize() );

        const auto tDataPtr = reinterpret_cast<const void*>( item.texcrdsData() );
        std::memcpy( static_cast<char*>( _stagingMapped ) + tOffset, tDataPtr, item.bufferTexcrdsSize() );

        const auto cDataPtr = reinterpret_cast<const void*>( item.clrsData() );
        std::memcpy( static_cast<char*>( _stagingMapped ) + cOffset, cDataPtr, item.bufferVertclrsSize() );

        const auto copyRegions = std::array<VkBufferCopy, 3>{
            VkBufferCopy{
                //
                .srcOffset = vOffset,
                .dstOffset = vOffset,
                .size = item.bufferVerticesSize(),
            },
            VkBufferCopy{
                //
                .srcOffset = tOffset,
                .dstOffset = tOffset,
                .size = item.bufferTexcrdsSize(),
            },
            VkBufferCopy{
                //
                .srcOffset = cOffset,
                .dstOffset = cOffset,
                .size = item.bufferVertclrsSize(),
            },
        };

        vkCmdCopyBuffer( cb, _stagingBuffer, _deviceBuffer, static_cast<uint32_t>( copyRegions.size() ),
                         copyRegions.data() );

        _verticesCount += item.lettersCount() * VERTICIES_PER_QUAD;
    }

    [[nodiscard]]
    auto deviceBuffers() const -> std::array<VkBuffer, 3> {
        //
        return std::array<VkBuffer, 3>{ _deviceBuffer, _deviceBuffer, _deviceBuffer };
    }

    [[nodiscard]]
    auto deviceOffsets() const -> std::array<VkDeviceSize, 3> {
        //
        return std::array<VkDeviceSize, 3>{ 0, _verticesSectionSize, _verticesSectionSize + _texcrdsSectionSize };
    }

    [[nodiscard]]
    auto verticesCount() const -> uint32_t {
        //
        return _verticesCount;
    }

    auto reset() -> void {
        //
        _verticesCount = 0;
    }

private:
    auto clean() -> void {
        auto* allocator = Context::instance().allocator();

        vmaDestroyBuffer( allocator, _stagingBuffer, _stagingAllocation );
        vmaDestroyBuffer( allocator, _deviceBuffer, _deviceAllocation );
    }

private:
    size_t _quadsCapacity{};

    uint32_t _verticesCount{};

    VkBuffer _stagingBuffer{ VK_NULL_HANDLE };
    VmaAllocation _stagingAllocation{ VK_NULL_HANDLE };

    void* _stagingMapped{};

    VkBuffer _deviceBuffer{ VK_NULL_HANDLE };
    VmaAllocation _deviceAllocation{ VK_NULL_HANDLE };

    size_t _verticesSectionSize{};
    size_t _texcrdsSectionSize{};
};

}  // namespace tire
