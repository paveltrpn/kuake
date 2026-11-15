module;

#include <array>
#include <cstddef>
#include <cstring>
#include <vector>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

export module pipeline : pipelineforwardlight;

import context;
import log;
import program;

import : pipeline;

namespace tire {

// Lights UBO byte layout (std140): vec4 posRadius[maxOmniLights] @ 0, vec4
// colorIntensity[maxOmniLights] @ 256, int lightsCount @ 512, padded to 528
// bytes (block alignment 16). Must match the packing in DrawVisitor.
constexpr size_t lightsPosRadiusBytes{ maxOmniLights * sizeof( float ) * 4 };

constexpr size_t lightsUboBytes{ lightsPosRadiusBytes * 2 + sizeof( float ) * 4 };

// ============================================================================
// ====================== PipelineForwardLight ================================
// ============================================================================

// Forward-lighting pipeline for indexed mesh drawables traversed by
// DrawVisitor. Fixed-function state and vertex input layout are intentionally
// identical to PipelineIndexedMesh - index handling is draw-time
// vkCmdBindIndexBuffer and vkCmdDrawIndexed in IndexedMeshBuffer::recordDrawCmd.
// The push constant range grows to three mat4 (projection, view, model, 192
// bytes, vertex stage) and the pipeline owns a host-visible persistently
// mapped lights UBO plus a descriptor set allocated from the shared context
// pool. Lights are packed and uploaded by DrawVisitor through the Pipeline
// lights virtuals.
export struct PipelineForwardLight final : Pipeline {
public:
    PipelineForwardLight() = default;

    PipelineForwardLight( const PipelineForwardLight& other ) = delete;

    auto operator=( const PipelineForwardLight& other ) -> PipelineForwardLight& = delete;

    ~PipelineForwardLight() override {
        vmaDestroyBuffer( Context::instance().allocator(), _lightsBuffer, _lightsAllocation );

        vkDestroyDescriptorSetLayout( Context::instance().device(), _lightsDescSetLayout, nullptr );
    }

    auto buildPipeline( const Program& program ) -> void override {
        // Add VERTEX stage
        if ( const auto module = program.get( ShaderStageType::VERTEX ); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_VERTEX_BIT,
                                                         .module = module,
                                                         .pName = "main" };
            _shaderStages.push_back( stage );
        }

        // Add FRAGMENT stage
        if ( const auto module = program.get( ShaderStageType::FRAGMENT ); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
                                                         .module = module,
                                                         .pName = "main" };
            _shaderStages.push_back( stage );
        }

        // Add TESSELATION_EVALUATION stage
        if ( const auto module = program.get( ShaderStageType::TESSELATION_EVAL ); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT,
                                                         .module = module,
                                                         .pName = "main" };
            _shaderStages.push_back( stage );
        }

        // Add TESSELATION CONTROL stage
        if ( const auto module = program.get<ShaderStageType::TESSELATION_CTRL>(); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT,
                                                         .module = module,
                                                         .pName = "main" };
            _shaderStages.push_back( stage );
        }

        // Add GEOMETRY stage
        if ( const auto module = program.get<ShaderStageType::GEOMETRY>(); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_GEOMETRY_BIT,
                                                         .module = module,
                                                         .pName = "main" };
            _shaderStages.push_back( stage );
        }

        // Add MESH stage
        if ( const auto module = program.get<ShaderStageType::MESH>(); module != VK_NULL_HANDLE ) {
            const VkPipelineShaderStageCreateInfo stage{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                         .pNext = nullptr,
                                                         .flags = 0,
                                                         .stage = VK_SHADER_STAGE_MESH_BIT_EXT,
                                                         .module = module,
                                                         .pName = "main" };
            _shaderStages.push_back( stage );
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

        const auto bindingDescriptions = std::array<VkVertexInputBindingDescription, 3>{
            positionBinding, normalBinding, texCoordBinding };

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

        const auto attributeDescriptions = std::array<VkVertexInputAttributeDescription, 3>{
            positionAttribute, normalAttribute, texCoordAttribute };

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
        // Pipeline layout - lights UBO descriptor set (fragment stage) plus push
        // constants holding projection + view + model matrices.
        // ===========================================================================

        const auto lightsBind = VkDescriptorSetLayoutBinding{
            //
            .binding = 0,
            .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
            .descriptorCount = 1,
            .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
        };

        const auto lightsDescSetCreateInfo = VkDescriptorSetLayoutCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .bindingCount = 1,
            .pBindings = &lightsBind,
        };

        if ( const auto err = vkCreateDescriptorSetLayout( Context::instance().device(), &lightsDescSetCreateInfo,
                                                           nullptr, &_lightsDescSetLayout );
             err != VK_SUCCESS ) {
            log::fatal()( "failed to create lights descriptor set layout with code {}!", string_VkResult( err ) );
        }

        std::array<VkDescriptorSetLayout, 1> descSetLayouts{ _lightsDescSetLayout };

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
            .stageCount = static_cast<uint32_t>( _shaderStages.size() ),
            .pStages = _shaderStages.data(),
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

        initLightsUbo();

        initLightsDescriptorSet();
    }

    [[nodiscard]] auto lightsDescriptorSet() const -> VkDescriptorSet override {
        //
        return _lightsDescSet;
    }

    // Copies the packed lights block into the persistently mapped UBO only when
    // its content changed (memcmp guard). Lights are static per run, so this
    // writes exactly once on the first frame before the first submit - safe
    // with any number of frames in flight.
    auto updateLights( const void* data, const size_t size ) -> void override {
        if ( size > lightsUboBytes ) {
            log::fatal()( "lights data block of {} bytes exceeds the lights UBO size {}", size, lightsUboBytes );
        }

        if ( std::memcmp( _lightsMapped, data, size ) == 0 ) {
            return;
        }

        std::memcpy( _lightsMapped, data, size );
    }

private:
    // Host-visible persistently mapped buffer backing the lights UBO, matching
    // the meshbuffer.cpp CPU_TO_GPU allocation pattern.
    auto initLightsUbo() -> void {
        const auto bufferInfo = VkBufferCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .pNext = nullptr,
            .size = lightsUboBytes,
            .usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        };

        const auto allocInfo = VmaAllocationCreateInfo{
            //
            .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT,
            .usage = VMA_MEMORY_USAGE_CPU_TO_GPU,
        };

        if ( const auto err = vmaCreateBuffer( Context::instance().allocator(), &bufferInfo, &allocInfo, &_lightsBuffer,
                                               &_lightsAllocation, nullptr );
             err != VK_SUCCESS ) {
            log::fatal()( "failed to create lights UBO buffer with code {}!", string_VkResult( err ) );
        }

        auto allocationInfo = VmaAllocationInfo{};

        vmaGetAllocationInfo( Context::instance().allocator(), _lightsAllocation, &allocationInfo );

        _lightsMapped = allocationInfo.pMappedData;
    }

    // One uniform buffer set from the shared descriptor pool. The set itself
    // dies with the pool (same lifetime as the MdlDrawable skin set).
    auto initLightsDescriptorSet() -> void {
        const auto allocInfo = VkDescriptorSetAllocateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .pNext = nullptr,
            .descriptorPool = Context::instance().descriptorPool(),
            .descriptorSetCount = 1,
            .pSetLayouts = &_lightsDescSetLayout,
        };

        if ( const auto err = vkAllocateDescriptorSets( Context::instance().device(), &allocInfo, &_lightsDescSet );
             err != VK_SUCCESS ) {
            log::fatal()( "PipelineForwardLight descriptor set allocation failed: {}", string_VkResult( err ) );
        }

        const auto bufferInfo = VkDescriptorBufferInfo{
            //
            .buffer = _lightsBuffer,
            .offset = 0,
            .range = lightsUboBytes,
        };

        const auto write = VkWriteDescriptorSet{
            //
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .pNext = nullptr,
            .dstSet = _lightsDescSet,
            .dstBinding = 0,
            .dstArrayElement = 0,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
            .pImageInfo = nullptr,
            .pBufferInfo = &bufferInfo,
            .pTexelBufferView = nullptr,
        };

        vkUpdateDescriptorSets( Context::instance().device(), 1, &write, 0, nullptr );
    }

private:
    VkDescriptorSetLayout _lightsDescSetLayout{ VK_NULL_HANDLE };

    VkDescriptorSet _lightsDescSet{ VK_NULL_HANDLE };

    VkBuffer _lightsBuffer{ VK_NULL_HANDLE };
    VmaAllocation _lightsAllocation{ VK_NULL_HANDLE };

    void* _lightsMapped{};
};

}  // namespace tire
