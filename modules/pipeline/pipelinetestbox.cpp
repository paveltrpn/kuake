module;

#include <cstring>
#include <format>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

export module pipeline : pipelinetestbox;

import context;
import log;
import program;
import : pipeline;

namespace tire {

export struct PiplineTestBox final : Pipeline {
    PiplineTestBox() = default;

    ~PiplineTestBox() override { vkDestroyPipelineCache( Context::instance().device(), _pipelineCache, nullptr ); }

    auto buildPipeline( const Program& program ) -> void override {
        std::vector<VkPipelineShaderStageCreateInfo> shaderStages{};

        // Add VERTEX stage
        if ( const auto module = program.get( ShaderStageType::VERTEX ); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_VERTEX_BIT,
                                                         .module = module,
                                                         .pName = "main" };
            shaderStages.push_back( stage );
        }

        // Add FRAGMENT stage
        if ( const auto module = program.get( ShaderStageType::FRAGMENT ); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
                                                         .module = module,
                                                         .pName = "main" };
            shaderStages.push_back( stage );
        }

        // Add TESSEALTION_EVALUATION stage
        if ( const auto module = program.get( ShaderStageType::TESSELATION_EVAL ); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT,
                                                         .module = module,
                                                         .pName = "main" };
            shaderStages.push_back( stage );
        }

        // Add TESSELATION CONTROL stage
        if ( const auto module = program.get<ShaderStageType::TESSELATION_CTRL>(); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT,
                                                         .module = module,
                                                         .pName = "main" };
            shaderStages.push_back( stage );
        }

        // Add GEOMETRY stage
        if ( const auto module = program.get<ShaderStageType::GEOMETRY>(); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_GEOMETRY_BIT,
                                                         .module = module,
                                                         .pName = "main" };
            shaderStages.push_back( stage );
        }

        // Add MESH stage
        if ( const auto module = program.get<ShaderStageType::MESH>(); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_MESH_BIT_EXT,
                                                         .module = module,
                                                         .pName = "main" };
            shaderStages.push_back( stage );
        }

        // Init fixed stages
        const VkPipelineVertexInputStateCreateInfo vertexInput{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .vertexBindingDescriptionCount = 0,
            .pVertexBindingDescriptions = nullptr,
            .vertexAttributeDescriptionCount = 0,
            .pVertexAttributeDescriptions = nullptr };

        const VkPipelineInputAssemblyStateCreateInfo inputAssembly{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
            .primitiveRestartEnable = VK_FALSE };

        const VkPipelineRasterizationStateCreateInfo rasterizer{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .depthClampEnable = VK_TRUE,
            .rasterizerDiscardEnable = VK_FALSE,
            .polygonMode = VK_POLYGON_MODE_FILL,
            .cullMode = VK_CULL_MODE_NONE,
            .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
            .depthBiasEnable = VK_FALSE,
            .depthBiasConstantFactor = 0.0f,
            .depthBiasClamp = 0.0f,
            .depthBiasSlopeFactor = 0.0f,
            .lineWidth = 1.0f };

        const VkPipelineMultisampleStateCreateInfo multisampling{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
            .sampleShadingEnable = VK_FALSE,
            .minSampleShading = 1.0f,
            .pSampleMask = nullptr,
            .alphaToCoverageEnable = VK_FALSE,
            .alphaToOneEnable = VK_FALSE };

        const VkPipelineColorBlendAttachmentState colorBlendAttachment{
            .blendEnable = VK_FALSE,
            .srcColorBlendFactor = VK_BLEND_FACTOR_ONE,
            .dstColorBlendFactor = VK_BLEND_FACTOR_ZERO,
            .colorBlendOp = VK_BLEND_OP_ADD,
            .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
            .dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO,
            .alphaBlendOp = VK_BLEND_OP_ADD,
            .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                              VK_COLOR_COMPONENT_A_BIT };

        const VkPipelineColorBlendStateCreateInfo colorBlending{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .logicOpEnable = VK_FALSE,
            .logicOp = VK_LOGIC_OP_COPY,
            .attachmentCount = 1,
            .pAttachments = &colorBlendAttachment,
            .blendConstants = { 0.0f, 0.0f, 0.0f, 0.0f } };

        const std::vector<VkDynamicState> dynamicStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
                                                            VK_DYNAMIC_STATE_LINE_WIDTH };

        const VkPipelineDynamicStateCreateInfo dynamicState{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .dynamicStateCount = static_cast<uint32_t>( dynamicStates.size() ),
            .pDynamicStates = dynamicStates.data() };

        // This pipeline layout initialization
        //setup push constants
        std::array<VkPushConstantRange, 1> constants{};
        constants[0] = VkPushConstantRange{
            .stageFlags = VK_SHADER_STAGE_VERTEX_BIT, .offset = 0, .size = ( sizeof( float ) * 16 * 2 ) };

        const VkPipelineLayoutCreateInfo pipelineLayoutInfo{ .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
                                                             .setLayoutCount = 0,
                                                             .pSetLayouts = nullptr,
                                                             .pushConstantRangeCount = constants.size(),
                                                             .pPushConstantRanges = constants.data() };

        if ( const auto err =
                 vkCreatePipelineLayout( Context::instance().device(), &pipelineLayoutInfo, nullptr, &_layout );
             err != VK_SUCCESS ) {
            throw std::runtime_error(
                std::format( "failed to create pipeline layout with code {}!", string_VkResult( err ) ) );
        } else {
            log::info()( "pipeline layout created!" );
        }

        VkPipelineViewportStateCreateInfo viewportState{};
        viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewportState.viewportCount = 1;
        viewportState.scissorCount = 1;

        VkPipelineDepthStencilStateCreateInfo depthStencil{};
        depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depthStencil.depthTestEnable = VK_TRUE;
        depthStencil.depthWriteEnable = VK_TRUE;
        depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
        depthStencil.depthBoundsTestEnable = VK_FALSE;
        depthStencil.minDepthBounds = 0.0f;
        depthStencil.maxDepthBounds = 1.0f;
        depthStencil.stencilTestEnable = VK_FALSE;
        depthStencil.front = {};
        depthStencil.back = {};

        // NOTE: pipeline cache!
        VkPipelineCacheCreateInfo pipelineCacheInfo;
        memset( &pipelineCacheInfo, 0, sizeof( pipelineCacheInfo ) );
        pipelineCacheInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
        vkCreatePipelineCache( Context::instance().device(), &pipelineCacheInfo, nullptr, &_pipelineCache );

        auto renderingInfo = VkPipelineRenderingCreateInfo{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
        renderingInfo.colorAttachmentCount = 1;
        renderingInfo.pColorAttachmentFormats = &Context::instance().surfaceFormat().format;
        renderingInfo.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
        renderingInfo.stencilAttachmentFormat = VK_FORMAT_UNDEFINED;  // no stencil

        // Create pipeline
        const VkGraphicsPipelineCreateInfo pipelineInfo{ .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
                                                         .pNext = &renderingInfo,
                                                         .stageCount = static_cast<uint32_t>( shaderStages.size() ),
                                                         .pStages = shaderStages.data(),
                                                         .pVertexInputState = &vertexInput,
                                                         .pInputAssemblyState = &inputAssembly,
                                                         .pViewportState = &viewportState,
                                                         .pRasterizationState = &rasterizer,
                                                         .pMultisampleState = &multisampling,
                                                         .pDepthStencilState = &depthStencil,
                                                         .pColorBlendState = &colorBlending,
                                                         .pDynamicState = &dynamicState,
                                                         .layout = _layout,
                                                         .renderPass = VK_NULL_HANDLE,
                                                         .subpass = 0,
                                                         .basePipelineHandle = VK_NULL_HANDLE,
                                                         .basePipelineIndex = -1 };

        if ( const auto err = vkCreateGraphicsPipelines( Context::instance().device(), _pipelineCache, 1, &pipelineInfo,
                                                         nullptr, &_pipeline );
             err != VK_SUCCESS ) {
            throw std::runtime_error(
                std::format( "failed to create graphics pipeline with code {}!", string_VkResult( err ) ) );
        } else {
            log::info()( "graphics pipeline created!" );
        }
    }

private:
    VkPipelineCache _pipelineCache{ VK_NULL_HANDLE };
};

}  // namespace tire
