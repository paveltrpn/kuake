module;

#include <vector>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

export module pipeline : pipeline;

import context;
import program;

namespace tire {

// Maximum omni lights uploaded per draw - mirrors kogl MAX_LIGHTS = 16. The
// GLSL side hardcodes the same value since GLSL cannot import C++ constants.
export constexpr size_t maxOmniLights{ 16 };

// Lights UBO byte size (std140): two vec4[maxOmniLights] arrays plus the
// lightsCount int slot padded to the 16-byte block alignment - 528 bytes for
// 16 lights.
export constexpr size_t lightsUboBytes{ maxOmniLights * sizeof( float ) * 8 + sizeof( float ) * 4 };

export struct Pipeline {
    Pipeline() = default;

    Pipeline( const Pipeline& other ) = delete;
    Pipeline( Pipeline&& other ) = delete;
    auto operator=( const Pipeline& other ) -> Pipeline& = delete;
    auto operator=( Pipeline&& other ) -> Pipeline& = delete;

    virtual ~Pipeline() {
        vkDestroyRenderPass( Context::instance().device(), _renderPass, nullptr );
        vkDestroyPipelineLayout( Context::instance().device(), _layout, nullptr );
        vkDestroyPipeline( Context::instance().device(), _pipeline, nullptr );
    }

    [[nodiscard]]
    auto pipeline() const -> VkPipeline {
        //
        return _pipeline;
    }

    [[nodiscard]] auto layout() const -> VkPipelineLayout {
        //
        return _layout;
    };

    [[nodiscard]] auto renderpass() const -> VkRenderPass {
        //
        return _renderPass;
    }

    // Descriptor set holding the packed omni lights UBO - VK_NULL_HANDLE for
    // pipelines without forward lighting (default).
    [[nodiscard]] virtual auto lightsDescriptorSet() const -> VkDescriptorSet {
        //
        return VK_NULL_HANDLE;
    }

    // Uploads the packed lights block into the pipeline-owned lights UBO.
    // No-op for pipelines without forward lighting (default).
    virtual auto updateLights( const void* data, const size_t size ) -> void {
        //
    }

    virtual auto buildPipeline( const Program& program ) -> void = 0;

protected:
    VkPipeline _pipeline{ VK_NULL_HANDLE };
    VkPipelineLayout _layout{ VK_NULL_HANDLE };
    VkRenderPass _renderPass{ VK_NULL_HANDLE };

    std::vector<VkPipelineShaderStageCreateInfo> _shaderStages{};
};

}  // namespace tire
