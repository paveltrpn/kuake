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
    MeshBuffer( MeshBuffer&& other ) = default;

    auto operator=( const MeshBuffer& other ) -> MeshBuffer& = delete;
    auto operator=( MeshBuffer&& other ) -> MeshBuffer& = default;

    virtual ~MeshBuffer() = default;

    virtual auto recordDrawCmd( const VkCommandBuffer cb ) -> void = 0;

protected:
    // Upload helper: staging CPU_TO_GPU buffer -> blocking copy command ->
    // device-local GPU_ONLY buffer. Returns (buffer, allocation).
    auto uploadToDeviceBufferImpl( const void* data, const size_t elementCount, const size_t elementSize,
                                   const VkBufferUsageFlags usage ) -> std::pair<VkBuffer, VmaAllocation> {
        const auto size = static_cast<VkDeviceSize>( elementCount * elementSize );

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

        std::memcpy( mappedPtr, data, size );

        vmaUnmapMemory( Context::instance().allocator(), stagingAllocation );

        // Device-local buffer.
        const auto deviceInfo = VkBufferCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .pNext = nullptr,
            .size = size,
            .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | usage,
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

    // Vertex attribute data upload.
    auto uploadToDeviceBuffer( const std::vector<float>& data, const VkBufferUsageFlags usage )
        -> std::pair<VkBuffer, VmaAllocation> {
        //
        return uploadToDeviceBufferImpl( data.data(), data.size(), sizeof( float ), usage );
    }

    // Index data upload.
    auto uploadToDeviceBuffer( const std::vector<uint32_t>& data, const VkBufferUsageFlags usage )
        -> std::pair<VkBuffer, VmaAllocation> {
        //
        return uploadToDeviceBufferImpl( data.data(), data.size(), sizeof( uint32_t ), usage );
    }
};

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

// ============================================================================
// ======================= IndexedMeshBuffer ==================================
// ============================================================================

export struct IndexedMeshBuffer final : MeshBuffer {
    IndexedMeshBuffer( const IndexedMesh& mesh )
        : _vertexCount{ static_cast<uint32_t>( mesh.vertices().size() / 3 ) }
        , _indexCount{ static_cast<uint32_t>( mesh.indices().size() ) } {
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

        auto indices = std::vector<uint32_t>{};
        indices.reserve( mesh.indices().size() );

        for ( const auto index : mesh.indices() ) {
            indices.push_back( static_cast<uint32_t>( index ) );
        }

        const auto [indicesBuffer, indicesAllocation] =
            uploadToDeviceBuffer( indices, VK_BUFFER_USAGE_INDEX_BUFFER_BIT );

        _indicesBuffer = indicesBuffer;
        _indicesAllocation = indicesAllocation;
    }

    IndexedMeshBuffer( const IndexedMeshBuffer& other ) = delete;

    IndexedMeshBuffer( IndexedMeshBuffer&& other ) noexcept {
        _vertexCount = other._vertexCount;
        _indexCount = other._indexCount;

        _verticesBuffer = std::exchange( other._verticesBuffer, VK_NULL_HANDLE );
        _verticesAllocation = std::exchange( other._verticesAllocation, VK_NULL_HANDLE );
        _normalsBuffer = std::exchange( other._normalsBuffer, VK_NULL_HANDLE );
        _normalsAllocation = std::exchange( other._normalsAllocation, VK_NULL_HANDLE );
        _txcoordsBuffer = std::exchange( other._txcoordsBuffer, VK_NULL_HANDLE );
        _txcoordsAllocation = std::exchange( other._txcoordsAllocation, VK_NULL_HANDLE );
        _indicesBuffer = std::exchange( other._indicesBuffer, VK_NULL_HANDLE );
        _indicesAllocation = std::exchange( other._indicesAllocation, VK_NULL_HANDLE );
    }

    auto operator=( const IndexedMeshBuffer& other ) -> IndexedMeshBuffer& = delete;

    auto operator=( IndexedMeshBuffer&& other ) noexcept -> IndexedMeshBuffer& {
        if ( this != &other ) {
            clean();

            _vertexCount = other._vertexCount;
            _indexCount = other._indexCount;

            _verticesBuffer = std::exchange( other._verticesBuffer, VK_NULL_HANDLE );
            _verticesAllocation = std::exchange( other._verticesAllocation, VK_NULL_HANDLE );
            _normalsBuffer = std::exchange( other._normalsBuffer, VK_NULL_HANDLE );
            _normalsAllocation = std::exchange( other._normalsAllocation, VK_NULL_HANDLE );
            _txcoordsBuffer = std::exchange( other._txcoordsBuffer, VK_NULL_HANDLE );
            _txcoordsAllocation = std::exchange( other._txcoordsAllocation, VK_NULL_HANDLE );
            _indicesBuffer = std::exchange( other._indicesBuffer, VK_NULL_HANDLE );
            _indicesAllocation = std::exchange( other._indicesAllocation, VK_NULL_HANDLE );
        }

        return *this;
    }

    ~IndexedMeshBuffer() {
        //
        clean();
    };

    auto recordDrawCmd( const VkCommandBuffer cb ) -> void override {
        const auto buffers = std::array<VkBuffer, 3>{ _verticesBuffer, _normalsBuffer, _txcoordsBuffer };
        const auto offsets = std::array<VkDeviceSize, 3>{ 0, 0, 0 };

        vkCmdBindVertexBuffers( cb, 0, static_cast<uint32_t>( buffers.size() ), buffers.data(), offsets.data() );

        vkCmdBindIndexBuffer( cb, _indicesBuffer, 0, VK_INDEX_TYPE_UINT32 );

        vkCmdDrawIndexed( cb, _indexCount, 1, 0, 0, 0 );
    }

    auto clean() -> void {
        auto* allocator = Context::instance().allocator();

        vmaDestroyBuffer( allocator, _verticesBuffer, _verticesAllocation );
        vmaDestroyBuffer( allocator, _normalsBuffer, _normalsAllocation );
        vmaDestroyBuffer( allocator, _txcoordsBuffer, _txcoordsAllocation );
        vmaDestroyBuffer( allocator, _indicesBuffer, _indicesAllocation );
    }

private:
    uint32_t _vertexCount{};
    uint32_t _indexCount{};

    VkBuffer _verticesBuffer{ VK_NULL_HANDLE };
    VmaAllocation _verticesAllocation{ VK_NULL_HANDLE };

    VkBuffer _normalsBuffer{ VK_NULL_HANDLE };
    VmaAllocation _normalsAllocation{ VK_NULL_HANDLE };

    VkBuffer _txcoordsBuffer{ VK_NULL_HANDLE };
    VmaAllocation _txcoordsAllocation{ VK_NULL_HANDLE };

    VkBuffer _indicesBuffer{ VK_NULL_HANDLE };
    VmaAllocation _indicesAllocation{ VK_NULL_HANDLE };
};

}  // namespace tire
