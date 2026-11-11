module;

#include <array>
#include <utility>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

#include "context/context.h"

export module mesh : interleavedmeshbuffer;

import : meshbuffer;
import : interleavedmesh;

namespace tire {

// ============================================================================
// ======================= InterleavedMeshBuffer ==============================
// ============================================================================

export struct InterleavedMeshBuffer final : MeshBuffer {
    InterleavedMeshBuffer( const InterleavedMesh& mesh )
        : _vertexCount{ static_cast<uint32_t>( mesh.mesh().size() / 8 ) } {
        const auto [buffer, allocation] = uploadToDeviceBuffer( mesh.mesh(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT );

        _buffer = buffer;
        _allocation = allocation;
    }

    InterleavedMeshBuffer( const InterleavedMeshBuffer& other ) = delete;

    InterleavedMeshBuffer( InterleavedMeshBuffer&& other ) noexcept {
        _vertexCount = other._vertexCount;

        _buffer = std::exchange( other._buffer, VK_NULL_HANDLE );
        _allocation = std::exchange( other._allocation, VK_NULL_HANDLE );
    }

    auto operator=( const InterleavedMeshBuffer& other ) -> InterleavedMeshBuffer& = delete;

    auto operator=( InterleavedMeshBuffer&& other ) noexcept -> InterleavedMeshBuffer& {
        if ( this != &other ) {
            clean();

            _vertexCount = other._vertexCount;

            _buffer = std::exchange( other._buffer, VK_NULL_HANDLE );
            _allocation = std::exchange( other._allocation, VK_NULL_HANDLE );
        }

        return *this;
    }

    ~InterleavedMeshBuffer() {
        //
        clean();
    };

    auto recordDrawCmd( const VkCommandBuffer cb ) -> void override {
        const auto buffers = std::array<VkBuffer, 1>{ _buffer };
        const auto offsets = std::array<VkDeviceSize, 1>{ 0 };

        vkCmdBindVertexBuffers( cb, 0, static_cast<uint32_t>( buffers.size() ), buffers.data(), offsets.data() );

        vkCmdDraw( cb, _vertexCount, 1, 0, 0 );
    }

    auto clean() -> void {
        //
        vmaDestroyBuffer( Context::instance().allocator(), _buffer, _allocation );
    }

private:
    uint32_t _vertexCount{};

    VkBuffer _buffer{ VK_NULL_HANDLE };
    VmaAllocation _allocation{ VK_NULL_HANDLE };
};

}  // namespace tire
