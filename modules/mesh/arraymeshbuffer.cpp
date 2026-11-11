module;

#include <array>
#include <utility>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

#include "context/context.h"

export module mesh : arraymeshbuffer;

import : meshbuffer;
import : arraysmesh;

namespace tire {

// ============================================================================
// ======================= ArrayMeshBuffer ====================================
// ============================================================================

export struct ArrayMeshBuffer final : MeshBuffer {
    ArrayMeshBuffer( const ArraysMesh& mesh )
        : _vertexCount{ static_cast<uint32_t>( mesh.vertices().size() / 3 ) } {
        const auto [verticesBuffer, verticesAllocation] =
            uploadToDeviceBuffer( mesh.vertices(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT );

        _verticesBuffer = verticesBuffer;
        _verticesAllocation = verticesAllocation;

        const auto [normalsBuffer, normalsAllocation] =
            uploadToDeviceBuffer( mesh.vnormals(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT );

        _normalsBuffer = normalsBuffer;
        _normalsAllocation = normalsAllocation;

        const auto [txcoordsBuffer, txcoordsAllocation] =
            uploadToDeviceBuffer( mesh.txcoords(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT );

        _txcoordsBuffer = txcoordsBuffer;
        _txcoordsAllocation = txcoordsAllocation;
    }

    ArrayMeshBuffer( const ArrayMeshBuffer& other ) = delete;

    ArrayMeshBuffer( ArrayMeshBuffer&& other ) noexcept {
        _vertexCount = other._vertexCount;

        _verticesBuffer = std::exchange( other._verticesBuffer, VK_NULL_HANDLE );
        _verticesAllocation = std::exchange( other._verticesAllocation, VK_NULL_HANDLE );
        _normalsBuffer = std::exchange( other._normalsBuffer, VK_NULL_HANDLE );
        _normalsAllocation = std::exchange( other._normalsAllocation, VK_NULL_HANDLE );
        _txcoordsBuffer = std::exchange( other._txcoordsBuffer, VK_NULL_HANDLE );
        _txcoordsAllocation = std::exchange( other._txcoordsAllocation, VK_NULL_HANDLE );
    }

    auto operator=( const ArrayMeshBuffer& other ) -> ArrayMeshBuffer& = delete;

    auto operator=( ArrayMeshBuffer&& other ) noexcept -> ArrayMeshBuffer& {
        if ( this != &other ) {
            clean();

            _vertexCount = other._vertexCount;

            _verticesBuffer = std::exchange( other._verticesBuffer, VK_NULL_HANDLE );
            _verticesAllocation = std::exchange( other._verticesAllocation, VK_NULL_HANDLE );
            _normalsBuffer = std::exchange( other._normalsBuffer, VK_NULL_HANDLE );
            _normalsAllocation = std::exchange( other._normalsAllocation, VK_NULL_HANDLE );
            _txcoordsBuffer = std::exchange( other._txcoordsBuffer, VK_NULL_HANDLE );
            _txcoordsAllocation = std::exchange( other._txcoordsAllocation, VK_NULL_HANDLE );
        }

        return *this;
    }

    ~ArrayMeshBuffer() {
        //
        clean();
    };

    auto recordDrawCmd( const VkCommandBuffer cb ) -> void override {
        const auto buffers = std::array<VkBuffer, 3>{ _verticesBuffer, _normalsBuffer, _txcoordsBuffer };
        const auto offsets = std::array<VkDeviceSize, 3>{ 0, 0, 0 };

        vkCmdBindVertexBuffers( cb, 0, static_cast<uint32_t>( buffers.size() ), buffers.data(), offsets.data() );

        vkCmdDraw( cb, _vertexCount, 1, 0, 0 );
    }

    auto clean() -> void {
        auto* allocator = Context::instance().allocator();

        vmaDestroyBuffer( allocator, _verticesBuffer, _verticesAllocation );
        vmaDestroyBuffer( allocator, _normalsBuffer, _normalsAllocation );
        vmaDestroyBuffer( allocator, _txcoordsBuffer, _txcoordsAllocation );
    }

private:
    uint32_t _vertexCount{};

    VkBuffer _verticesBuffer{ VK_NULL_HANDLE };
    VmaAllocation _verticesAllocation{ VK_NULL_HANDLE };

    VkBuffer _normalsBuffer{ VK_NULL_HANDLE };
    VmaAllocation _normalsAllocation{ VK_NULL_HANDLE };

    VkBuffer _txcoordsBuffer{ VK_NULL_HANDLE };
    VmaAllocation _txcoordsAllocation{ VK_NULL_HANDLE };
};

}  // namespace tire
