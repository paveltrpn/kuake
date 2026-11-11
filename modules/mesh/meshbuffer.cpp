module;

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

}  // namespace tire
