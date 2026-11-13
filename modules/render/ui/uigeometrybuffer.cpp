module;

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>

#include <vulkan/vulkan.h>
#include "vulkan/vulkan_core.h"
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

export module render : uigeometrybuffer;

import log;
import ui;
import vkresources;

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
    explicit UiGeometryBuffer( size_t quadsCount );

    UiGeometryBuffer( const UiGeometryBuffer& other ) = delete;

    UiGeometryBuffer( UiGeometryBuffer&& other ) = default;

    auto operator=( const UiGeometryBuffer& other ) -> UiGeometryBuffer& = delete;

    auto operator=( UiGeometryBuffer&& other ) -> UiGeometryBuffer& = default;

    ~UiGeometryBuffer() = default;

    template <UiGeometrySource T>
    auto updateGeometry( const T& item, VkCommandBuffer cb ) -> void {
        const auto maxVerticesCount = _quadsCapacity * VERTICIES_PER_QUAD;
        const auto itemVerticesCount = item.lettersCount() * VERTICIES_PER_QUAD;

        if ( _verticesCount + itemVerticesCount > maxVerticesCount ) {
            log::fatal()( "UiGeometryBuffer overflow: vertices {}, incoming vertices {}, max vertices {}",
                          _verticesCount, itemVerticesCount, maxVerticesCount );
        }

        const auto vOffset = _verticesCount * 3 * sizeof( float );
        const auto tOffset = _verticesCount * 2 * sizeof( float );
        const auto cOffset = _verticesCount * 4 * sizeof( float );

        const auto vDataPtr = reinterpret_cast<const void*>( item.verteciesData() );
        _vBuf.fillBuffer( vDataPtr, item.bufferVerticesSize(), vOffset );

        const auto tDataPtr = reinterpret_cast<const void*>( item.texcrdsData() );
        _tBuf.fillBuffer( tDataPtr, item.bufferTexcrdsSize(), tOffset );

        const auto cDataPtr = reinterpret_cast<const void*>( item.clrsData() );
        _cBuf.fillBuffer( cDataPtr, item.bufferVertclrsSize(), cOffset );

        VkBufferCopy copyVrt{
            //
            .srcOffset = vOffset,
            .dstOffset = vOffset,
            .size = item.bufferVerticesSize(),
        };

        vkCmdCopyBuffer( cb, _vBuf.stagingBuffer(), _vBuf.deviceBuffer(), 1, &copyVrt );

        VkBufferCopy copyTxc{
            //
            .srcOffset = tOffset,
            .dstOffset = tOffset,
            .size = item.bufferTexcrdsSize(),
        };

        vkCmdCopyBuffer( cb, _tBuf.stagingBuffer(), _tBuf.deviceBuffer(), 1, &copyTxc );

        VkBufferCopy copyClrs{
            //
            .srcOffset = cOffset,
            .dstOffset = cOffset,
            .size = item.bufferVertclrsSize(),
        };

        vkCmdCopyBuffer( cb, _cBuf.stagingBuffer(), _cBuf.deviceBuffer(), 1, &copyClrs );

        _verticesCount += item.lettersCount() * VERTICIES_PER_QUAD;
    }

    [[nodiscard]]
    auto deviceBuffers() const -> std::array<VkBuffer, 3> {
        //
        return std::array<VkBuffer, 3>{ _vBuf.deviceBuffer(), _tBuf.deviceBuffer(), _cBuf.deviceBuffer() };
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
    size_t _quadsCapacity{};

    uint32_t _verticesCount{};

    BufferObject _vBuf;
    BufferObject _tBuf;
    BufferObject _cBuf;
};

UiGeometryBuffer::UiGeometryBuffer( size_t quadsCount )
    : _quadsCapacity{ quadsCount }
    , _vBuf{ BufferObject{ quadsCount * VERTICIES_PER_QUAD * 3 * sizeof( float ) } }
    , _tBuf{ BufferObject{ quadsCount * VERTICIES_PER_QUAD * 2 * sizeof( float ) } }
    , _cBuf{ BufferObject{ quadsCount * VERTICIES_PER_QUAD * 4 * sizeof( float ) } } {
}

}  // namespace tire
