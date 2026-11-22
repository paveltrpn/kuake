module;

#include <vulkan/vulkan.h>
#include "vulkan/vulkan_core.h"
#include <vulkan/vk_enum_string_helper.h>

export module console : consolerender;

namespace tire {

// ============================================================================
// =================== ConsoleRender ==========================================
// ============================================================================

export struct ConsoleRender {
    ConsoleRender() = default;

    ConsoleRender( const ConsoleRender& other ) = delete;

    ConsoleRender( ConsoleRender&& other ) = delete;

    auto operator=( const ConsoleRender& other ) -> ConsoleRender& = delete;

    auto operator=( ConsoleRender&& other ) -> ConsoleRender& = delete;

    virtual ~ConsoleRender() = default;

    virtual auto uploadCmd( const VkCommandBuffer cb, uint32_t frameId ) -> void = 0;

    virtual auto drawCmd( const VkCommandBuffer cb, uint32_t frameId ) -> void = 0;

    virtual auto flush( uint32_t frameId ) -> void = 0;
};

}  // namespace tire
