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
export constexpr auto d_maxOmniLights = size_t{ 16 };

// Lights UBO byte size (std140): two vec4[d_maxOmniLights] arrays plus the
// lightsCount int slot padded to the 16-byte block alignment - 528 bytes for
// 16 lights.
export constexpr auto d_lightsUboBytes = size_t{ d_maxOmniLights * sizeof( float ) * 8 + sizeof( float ) * 4 };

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
    // Builds the pipeline shader stage create infos for every stage present
    // in the program - stages without a module are skipped.
    [[nodiscard]] auto createShaderStages( const Program& program ) -> std::vector<VkPipelineShaderStageCreateInfo> {
        std::vector<VkPipelineShaderStageCreateInfo> stages{};

        // Add VERTEX stage
        if ( const auto module = program.get<ShaderStageType::VERTEX>(); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_VERTEX_BIT,
                                                         .module = module,
                                                         .pName = "main" };
            stages.push_back( stage );
        }

        // Add FRAGMENT stage
        if ( const auto module = program.get<ShaderStageType::FRAGMENT>(); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
                                                         .module = module,
                                                         .pName = "main" };
            stages.push_back( stage );
        }

        // Add TESSELLATION_EVALUATION stage
        if ( const auto module = program.get<ShaderStageType::TESSELATION_EVAL>(); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT,
                                                         .module = module,
                                                         .pName = "main" };
            stages.push_back( stage );
        }

        // Add TESSELLATION CONTROL stage
        if ( const auto module = program.get<ShaderStageType::TESSELATION_CTRL>(); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT,
                                                         .module = module,
                                                         .pName = "main" };
            stages.push_back( stage );
        }

        // Add GEOMETRY stage
        if ( const auto module = program.get<ShaderStageType::GEOMETRY>(); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_GEOMETRY_BIT,
                                                         .module = module,
                                                         .pName = "main" };
            stages.push_back( stage );
        }

        // Add MESH stage
        if ( const auto module = program.get<ShaderStageType::MESH>(); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_MESH_BIT_EXT,
                                                         .module = module,
                                                         .pName = "main" };
            stages.push_back( stage );
        }

        return stages;
    }

protected:
    VkPipeline _pipeline{ VK_NULL_HANDLE };
    VkPipelineLayout _layout{ VK_NULL_HANDLE };
    VkRenderPass _renderPass{ VK_NULL_HANDLE };
};

}  // namespace tire
