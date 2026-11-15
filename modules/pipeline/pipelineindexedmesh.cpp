module;

#include <array>
#include <vector>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

export module pipeline : pipelineindexedmesh;

import context;
import log;
import program;
import : pipeline;

namespace tire {

// ============================================================================
// ======================= PipelineIndexedMesh ================================
// ============================================================================

export struct PipelineIndexedMesh final : Pipeline {
    PipelineIndexedMesh() = default;

    PipelineIndexedMesh( const PipelineIndexedMesh& other ) = delete;

    auto operator=( const PipelineIndexedMesh& other ) -> PipelineIndexedMesh& = delete;

    ~PipelineIndexedMesh() override = default;

    // Fixed-function state and vertex input layout are intentionally identical
    // to PipelineArrayMesh - index handling is draw-time vkCmdBindIndexBuffer
    // and vkCmdDrawIndexed in IndexedMeshBuffer::recordDrawCmd, not pipeline
    // state. The separate class exists per the pipeline-per-buffer-type split.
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

        // Add TESSELATION_EVALUATION stage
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

        // ===========================================================================
        // Vertex input state - binding order matches IndexedMeshBuffer::recordDrawCmd
        // (vertices, normals, texcoords bound at firstBinding 0).
        // ===========================================================================

        const auto positionBinding = VkVertexInputBindingDescription{
            //
            .binding = 0,
            .stride = sizeof( float ) * 3,
            .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
        };

        const auto normalBinding = VkVertexInputBindingDescription{
            //
            .binding = 1,
            .stride = sizeof( float ) * 3,
            .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
        };

        const auto texCoordBinding = VkVertexInputBindingDescription{
            //
            .binding = 2,
            .stride = sizeof( float ) * 2,
            .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
        };

        const auto bindingDescriptions =
            std::array<VkVertexInputBindingDescription, 3>{ positionBinding, normalBinding, texCoordBinding };

        const auto positionAttribute = VkVertexInputAttributeDescription{
            //
            .location = 0,
            .binding = 0,
            .format = VK_FORMAT_R32G32B32_SFLOAT,
            .offset = 0,
        };

        const auto normalAttribute = VkVertexInputAttributeDescription{
            //
            .location = 1,
            .binding = 1,
            .format = VK_FORMAT_R32G32B32_SFLOAT,
            .offset = 0,
        };

        const auto texCoordAttribute = VkVertexInputAttributeDescription{
            //
            .location = 2,
            .binding = 2,
            .format = VK_FORMAT_R32G32_SFLOAT,
            .offset = 0,
        };

        const auto attributeDescriptions =
            std::array<VkVertexInputAttributeDescription, 3>{ positionAttribute, normalAttribute, texCoordAttribute };

        const auto vertexInput = VkPipelineVertexInputStateCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .vertexBindingDescriptionCount = static_cast<uint32_t>( bindingDescriptions.size() ),
            .pVertexBindingDescriptions = bindingDescriptions.data(),
            .vertexAttributeDescriptionCount = static_cast<uint32_t>( attributeDescriptions.size() ),
            .pVertexAttributeDescriptions = attributeDescriptions.data(),
        };

        const auto inputAssembly = VkPipelineInputAssemblyStateCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
            .primitiveRestartEnable = VK_FALSE,
        };

        const auto rasterizer = VkPipelineRasterizationStateCreateInfo{
            //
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
            .lineWidth = 1.0f,
        };

        const auto multisampling = VkPipelineMultisampleStateCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
            .sampleShadingEnable = VK_FALSE,
            .minSampleShading = 1.0f,
            .pSampleMask = nullptr,
            .alphaToCoverageEnable = VK_FALSE,
            .alphaToOneEnable = VK_FALSE,
        };

        const auto colorBlendAttachment = VkPipelineColorBlendAttachmentState{
            //
            .blendEnable = VK_FALSE,
            .srcColorBlendFactor = VK_BLEND_FACTOR_ONE,
            .dstColorBlendFactor = VK_BLEND_FACTOR_ZERO,
            .colorBlendOp = VK_BLEND_OP_ADD,
            .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
            .dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO,
            .alphaBlendOp = VK_BLEND_OP_ADD,
            .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                              VK_COLOR_COMPONENT_A_BIT,
        };

        const auto colorBlending = VkPipelineColorBlendStateCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .logicOpEnable = VK_FALSE,
            .logicOp = VK_LOGIC_OP_COPY,
            .attachmentCount = 1,
            .pAttachments = &colorBlendAttachment,
            .blendConstants = { 0.0f, 0.0f, 0.0f, 0.0f },
        };

        const auto dynamicStates = std::vector<VkDynamicState>{
            VK_DYNAMIC_STATE_VIEWPORT,
            VK_DYNAMIC_STATE_SCISSOR,
            VK_DYNAMIC_STATE_LINE_WIDTH,
        };

        const auto dynamicState = VkPipelineDynamicStateCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .dynamicStateCount = static_cast<uint32_t>( dynamicStates.size() ),
            .pDynamicStates = dynamicStates.data(),
        };

        const auto viewportState = VkPipelineViewportStateCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
            .viewportCount = 1,
            .scissorCount = 1,
        };

        const auto depthStencil = VkPipelineDepthStencilStateCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
            .depthTestEnable = VK_TRUE,
            .depthWriteEnable = VK_TRUE,
            .depthCompareOp = VK_COMPARE_OP_LESS,
            .depthBoundsTestEnable = VK_FALSE,
            .stencilTestEnable = VK_FALSE,
            .front = {},
            .back = {},
            .minDepthBounds = 0.0f,
            .maxDepthBounds = 1.0f,
        };

        // ===========================================================================
        // Pipeline layout - push constants hold projection + view + model
        // matrices (three mat4 = 192 bytes, vertex stage) for DrawVisitor.
        // ===========================================================================

        const auto projectionViewModelPc = VkPushConstantRange{
            //
            .stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
            .offset = 0,
            .size = sizeof( float ) * 16 * 3,
        };

        const auto pushConstantRanges = std::array<VkPushConstantRange, 1>{ projectionViewModelPc };

        const auto pipelineLayoutInfo = VkPipelineLayoutCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .setLayoutCount = 0,
            .pSetLayouts = nullptr,
            .pushConstantRangeCount = static_cast<uint32_t>( pushConstantRanges.size() ),
            .pPushConstantRanges = pushConstantRanges.data(),
        };

        if ( const auto err =
                 vkCreatePipelineLayout( Context::instance().device(), &pipelineLayoutInfo, nullptr, &_layout );
             err != VK_SUCCESS ) {
            log::fatal()( "failed to create pipeline layout with code {}!", string_VkResult( err ) );
        }

        auto renderingInfo = VkPipelineRenderingCreateInfo{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
        renderingInfo.colorAttachmentCount = 1;
        renderingInfo.pColorAttachmentFormats = &Context::instance().surfaceFormat().format;
        renderingInfo.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
        renderingInfo.stencilAttachmentFormat = VK_FORMAT_UNDEFINED;  // no stencil

        // Create pipeline
        const auto pipelineInfo = VkGraphicsPipelineCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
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
            .basePipelineIndex = -1,
        };

        if ( const auto err = vkCreateGraphicsPipelines( Context::instance().device(), VK_NULL_HANDLE, 1, &pipelineInfo,
                                                         nullptr, &_pipeline );
             err != VK_SUCCESS ) {
            log::fatal()( "failed to create graphics pipeline with code {}!", string_VkResult( err ) );
        }
    }
};

}  // namespace tire
