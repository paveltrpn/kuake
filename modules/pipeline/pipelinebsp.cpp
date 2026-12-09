module;

#include <array>
#include <cstddef>
#include <vector>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

export module pipeline : pipelinebsp;

import context;
import log;
import program;

import : pipeline;

namespace tire {

// Size of the bindless base texture array, the GLSL side hardcodes the same
// number since GLSL cannot import C++ constants.
constexpr auto d_bspBindlessTextures = size_t{ 512 };

// ============================================================================
// ============================== PipelineBsp =================================
// ============================================================================

// Fixed-function pipeline for BSP map geometry rendered by BspDrawVisitor.
// Vertex input matches the one-buffer draw contract of
// BspBuffer::recordDrawCmd: a single interleaved binding of 11 floats per
// vertex (pos3 + normal3 + uv2 + lmuv2 + texidx, 44 bytes), the raw tail
// uint carries the per-face texture index into the bindless array. No
// culling: the winding of the fan-expanded faces combined with the GL
// orientation flip is unverified, culling is a follow-up. Layout holds one
// descriptor set (set 0) with two combined image sampler bindings, binding 0
// = a 512-slot bindless base texture array flagged PARTIALLY_BOUND (BspDrawable
// writes only the used slots at construction) and binding 1 = lightmap atlas,
// plus vertex-stage push constants holding projection + view + model (three
// mat4 = 192 bytes). There is no lights UBO and no lights descriptor set,
// lightmaps light the map.
export struct PipelineBsp final : Pipeline {
    PipelineBsp() = default;

    PipelineBsp( const PipelineBsp& other ) = delete;

    auto operator=( const PipelineBsp& other ) -> PipelineBsp& = delete;

    ~PipelineBsp() override {
        vkDestroyDescriptorSetLayout( Context::instance().device(), _textureDescSetLayout, nullptr );
    }

    auto buildPipeline( const Program& program ) -> void override {
        const auto shaderStages = createShaderStages( program );

        // ===========================================================================
        // Vertex input state - matches BspBuffer::recordDrawCmd: binding 0 is the
        // interleaved triangle list of pos3 + normal3 + uv2 + lmuv2 + texidx,
        // stride 44 bytes, the texidx tail is a raw R32_UINT texture index.
        // ===========================================================================

        const auto interleavedBinding = VkVertexInputBindingDescription{
            //
            .binding = 0,
            .stride = sizeof( float ) * 11,
            .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
        };

        const auto bindingDescriptions = std::array<VkVertexInputBindingDescription, 1>{ interleavedBinding };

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
            .binding = 0,
            .format = VK_FORMAT_R32G32B32_SFLOAT,
            .offset = sizeof( float ) * 3,
        };

        const auto texCoordAttribute = VkVertexInputAttributeDescription{
            //
            .location = 2,
            .binding = 0,
            .format = VK_FORMAT_R32G32_SFLOAT,
            .offset = sizeof( float ) * 6,
        };

        const auto lmTexCoordAttribute = VkVertexInputAttributeDescription{
            //
            .location = 3,
            .binding = 0,
            .format = VK_FORMAT_R32G32_SFLOAT,
            .offset = sizeof( float ) * 8,
        };

        const auto texIndexAttribute = VkVertexInputAttributeDescription{
            //
            .location = 4,
            .binding = 0,
            .format = VK_FORMAT_R32_UINT,
            .offset = sizeof( float ) * 10,
        };

        const auto attributeDescriptions = std::array<VkVertexInputAttributeDescription, 5>{
            positionAttribute, normalAttribute, texCoordAttribute, lmTexCoordAttribute, texIndexAttribute
        };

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
        // Pipeline layout - one texture descriptor set (set 0, owned per
        // BspDrawable) with two combined image sampler bindings, binding 0 is
        // the d_bspBindlessTextures sized base texture array flagged
        // PARTIALLY_BOUND and binding 1 is the lightmap atlas, plus push
        // constants holding projection + view + model matrices (three mat4 = 192
        // bytes, vertex stage).
        // ===========================================================================

        const auto bindings = std::array<VkDescriptorSetLayoutBinding, 2>{
            VkDescriptorSetLayoutBinding{
                //
                .binding = 0,
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .descriptorCount = static_cast<uint32_t>( d_bspBindlessTextures ),
                .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
            },
            VkDescriptorSetLayoutBinding{
                //
                .binding = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .descriptorCount = 1,
                .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
            },
        };

        // Only the bindless array is partially bound, the unwritten tail slots
        // are never dynamically sampled.
        const auto bindingFlags = std::array<VkDescriptorBindingFlags, 2>{
            VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT, 0
        };

        const auto bindingFlagsInfo = VkDescriptorSetLayoutBindingFlagsCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO,
            .pNext = nullptr,
            .bindingCount = static_cast<uint32_t>( bindingFlags.size() ),
            .pBindingFlags = bindingFlags.data(),
        };

        const auto textureDescSetCreateInfo = VkDescriptorSetLayoutCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .pNext = &bindingFlagsInfo,
            .flags = 0,
            .bindingCount = static_cast<uint32_t>( bindings.size() ),
            .pBindings = bindings.data(),
        };

        if ( const auto err = vkCreateDescriptorSetLayout( Context::instance().device(), &textureDescSetCreateInfo,
                                                           nullptr, &_textureDescSetLayout );
             err != VK_SUCCESS ) {
            log::fatal( "PipelineBsp descriptor set layout creation failed: {}", string_VkResult( err ) );
        }

        const auto descSetLayouts = std::array<VkDescriptorSetLayout, 1>{ _textureDescSetLayout };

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
            .setLayoutCount = static_cast<uint32_t>( descSetLayouts.size() ),
            .pSetLayouts = descSetLayouts.data(),
            .pushConstantRangeCount = static_cast<uint32_t>( pushConstantRanges.size() ),
            .pPushConstantRanges = pushConstantRanges.data(),
        };

        if ( const auto err =
                 vkCreatePipelineLayout( Context::instance().device(), &pipelineLayoutInfo, nullptr, &_layout );
             err != VK_SUCCESS ) {
            log::fatal( "failed to create pipeline layout with code {}!", string_VkResult( err ) );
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
            log::fatal( "failed to create graphics pipeline with code {}!", string_VkResult( err ) );
        }
    }

    [[nodiscard]] auto pipelineSescSetsLayout() const -> std::array<VkDescriptorSetLayout, 1> {
        //
        return { _textureDescSetLayout };
    }

private:
    VkDescriptorSetLayout _textureDescSetLayout{};
};

}  // namespace tire
