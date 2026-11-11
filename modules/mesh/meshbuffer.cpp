module;

#include <array>
#include <cstddef>
#include <cstring>
#include <print>
#include <utility>
#include <vector>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

#include "context/context.h"

export module mesh : meshbuffer;

import : mesh;

namespace tire {

// ============================================================================
// ======================= MeshBuffer =========================================
// ============================================================================

export struct MeshBuffer {
    MeshBuffer() = default;
    MeshBuffer( const MeshBuffer& other ) = delete;
    MeshBuffer( MeshBuffer&& other ) = delete;

    auto operator=( const MeshBuffer& other ) -> MeshBuffer& = delete;
    auto operator=( MeshBuffer&& other ) -> MeshBuffer& = delete;

    virtual ~MeshBuffer() = default;

    virtual auto recordDraw( const VkCommandBuffer cb ) -> void = 0;

protected:
    // Upload helper: staging CPU_TO_GPU buffer -> blocking copy command ->
    // device-local GPU_ONLY vertex buffer. Returns (buffer, allocation).
    auto uploadToDeviceBuffer( const std::vector<float>& data ) -> std::pair<VkBuffer, VmaAllocation> {
        const auto size = static_cast<VkDeviceSize>( data.size() * sizeof( float ) );

        auto stagingBuffer = VkBuffer{ VK_NULL_HANDLE };
        auto stagingAllocation = VmaAllocation{ VK_NULL_HANDLE };
        auto deviceBuffer = VkBuffer{ VK_NULL_HANDLE };
        auto deviceAllocation = VmaAllocation{ VK_NULL_HANDLE };

        // Staging buffer.
        const auto stagingInfo = VkBufferCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .pNext = nullptr,
            .size = size,
            .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        };

        const auto stagingAllocInfo = VmaAllocationCreateInfo{
            //
            .usage = VMA_MEMORY_USAGE_CPU_TO_GPU,
        };

        {
            const auto err = vmaCreateBuffer( Context::instance().allocator(), &stagingInfo, &stagingAllocInfo,
                                              &stagingBuffer, &stagingAllocation, nullptr );
            if ( err != VK_SUCCESS ) {
                // NOTE: fatal.
                std::println( "error while creating staging buffer {}", string_VkResult( err ) );
                std::terminate();
            }
        }

        // Copy data into the staging buffer.
        void* mappedPtr{};
        vmaMapMemory( Context::instance().allocator(), stagingAllocation, &mappedPtr );

        std::memcpy( mappedPtr, data.data(), size );

        vmaUnmapMemory( Context::instance().allocator(), stagingAllocation );

        // Device-local vertex buffer.
        const auto deviceInfo = VkBufferCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .pNext = nullptr,
            .size = size,
            .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        };

        const auto deviceAllocInfo = VmaAllocationCreateInfo{
            //
            .flags = 0,
            .usage = VMA_MEMORY_USAGE_GPU_ONLY,
            .requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
        };

        {
            const auto err = vmaCreateBuffer( Context::instance().allocator(), &deviceInfo, &deviceAllocInfo,
                                              &deviceBuffer, &deviceAllocation, nullptr );
            if ( err != VK_SUCCESS ) {
                // NOTE: fatal.
                std::println( "error while creating device buffer {}", string_VkResult( err ) );
                std::terminate();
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
                .size = size,
            };

            vkCmdCopyBuffer( command.buffer(), stagingBuffer, deviceBuffer, 1, &region );

            command.end();
        }

        vmaDestroyBuffer( Context::instance().allocator(), stagingBuffer, stagingAllocation );

        return { deviceBuffer, deviceAllocation };
    }
};

// ============================================================================
// ======================= ArrayMeshBuffer ====================================
// ============================================================================

export struct ArrayMeshBuffer final : MeshBuffer {
    ArrayMeshBuffer( const ArraysMesh& mesh )
        : _vertexCount{ static_cast<uint32_t>( mesh.vertices().size() / 3 ) } {
        const auto [verticesBuffer, verticesAllocation] = uploadToDeviceBuffer( mesh.vertices() );

        _verticesBuffer = verticesBuffer;
        _verticesAllocation = verticesAllocation;

        const auto [normalsBuffer, normalsAllocation] = uploadToDeviceBuffer( mesh.vnormals() );

        _normalsBuffer = normalsBuffer;
        _normalsAllocation = normalsAllocation;
    }

    ArrayMeshBuffer( const ArrayMeshBuffer& other ) = delete;
    ArrayMeshBuffer( ArrayMeshBuffer&& other ) = delete;

    auto operator=( const ArrayMeshBuffer& other ) -> ArrayMeshBuffer& = delete;
    auto operator=( ArrayMeshBuffer&& other ) -> ArrayMeshBuffer& = delete;

    ~ArrayMeshBuffer() {
        //
        clean();
    };

    auto recordDraw( const VkCommandBuffer cb ) -> void override {
        const auto buffers = std::array<VkBuffer, 2>{ _verticesBuffer, _normalsBuffer };
        const auto offsets = std::array<VkDeviceSize, 2>{ 0, 0 };

        vkCmdBindVertexBuffers( cb, 0, static_cast<uint32_t>( buffers.size() ), buffers.data(), offsets.data() );

        vkCmdDraw( cb, _vertexCount, 1, 0, 0 );
    }

    auto clean() -> void {
        auto* allocator = Context::instance().allocator();

        vmaDestroyBuffer( allocator, _verticesBuffer, _verticesAllocation );
        vmaDestroyBuffer( allocator, _normalsBuffer, _normalsAllocation );
    }

private:
    // NOTE: deliberate fix over kogl - draw count is the vertex count, not
    // the float count (kogl's GL buffer passed vertices.size, 3x too many).
    uint32_t _vertexCount{};

    VkBuffer _verticesBuffer{ VK_NULL_HANDLE };
    VmaAllocation _verticesAllocation{ VK_NULL_HANDLE };

    VkBuffer _normalsBuffer{ VK_NULL_HANDLE };
    VmaAllocation _normalsAllocation{ VK_NULL_HANDLE };
};

// ============================================================================
// ======================= InterleavedMeshBuffer ==============================
// ============================================================================

export struct InterleavedMeshBuffer final : MeshBuffer {
    InterleavedMeshBuffer( const InterleavedMesh& mesh )
        : _vertexCount{ static_cast<uint32_t>( mesh.mesh().size() / 8 ) } {
        const auto [buffer, allocation] = uploadToDeviceBuffer( mesh.mesh() );

        _buffer = buffer;
        _allocation = allocation;
    }

    InterleavedMeshBuffer( const InterleavedMeshBuffer& other ) = delete;
    InterleavedMeshBuffer( InterleavedMeshBuffer&& other ) = delete;

    auto operator=( const InterleavedMeshBuffer& other ) -> InterleavedMeshBuffer& = delete;
    auto operator=( InterleavedMeshBuffer&& other ) -> InterleavedMeshBuffer& = delete;

    ~InterleavedMeshBuffer() {
        //
        clean();
    };

    auto recordDraw( const VkCommandBuffer cb ) -> void override {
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
    // NOTE: deliberate fix over kogl - draw count is the vertex count
    // (8 floats per vertex: pos3 + nrm3 + uv2).
    uint32_t _vertexCount{};

    VkBuffer _buffer{ VK_NULL_HANDLE };
    VmaAllocation _allocation{ VK_NULL_HANDLE };
};

}  // namespace tire
