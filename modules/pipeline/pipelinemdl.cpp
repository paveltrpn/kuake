module;

#include <array>
#include <cstddef>
#include <cstring>
#include <vector>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

export module pipeline : pipelinemdl;

import context;
import log;
import program;

import : pipeline;

namespace tire {

// ============================================================================
// ============================ PipelineMdl ===================================
// ============================================================================

export struct PipelineMdl final : Pipeline {
    PipelineMdl() = default;

    PipelineMdl( const PipelineMdl& other ) = delete;

    auto operator=( const PipelineMdl& other ) -> PipelineMdl& = delete;

    ~PipelineMdl() override {
        vmaDestroyBuffer( Context::instance().allocator(), _lightsBuffer, _lightsAllocation );

        vkDestroyDescriptorSetLayout( Context::instance().device(), _lightsDescSetLayout, nullptr );

        vkDestroyDescriptorSetLayout( Context::instance().device(), _textureDescSetLayout, nullptr );
    }

    // Fixed-function state and vertex input layout match the one-buffer draw
    // contract of MdlBuffer::recordDrawCmd - two vertex bindings from the same
    // device buffer, binding 0 for the per-pose pos3+normal3 interleaved
    // triangle list and binding 1 for the frame-invariant uv2 section whose
    // offset is supplied at draw time. No culling since the buffer stores
    // backfaces with reversed winding.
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
        // Vertex input state - matches MdlBuffer::recordDrawCmd: binding 0 is the
        // per-pose pos3 + normal3 interleaved triangle list (stride 24 bytes),
        // binding 1 is the frame-invariant uv2 section (stride 8 bytes) whose
        // buffer offset is provided at draw time.
        // ===========================================================================

        const auto positionNormalBinding = VkVertexInputBindingDescription{
            //
            .binding = 0,
            .stride = sizeof( float ) * 6,
            .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
        };

        const auto texCoordBinding = VkVertexInputBindingDescription{
            //
            .binding = 1,
            .stride = sizeof( float ) * 2,
            .inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
        };

        const auto bindingDescriptions =
            std::array<VkVertexInputBindingDescription, 2>{ positionNormalBinding, texCoordBinding };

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
            .binding = 1,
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
        // Pipeline layout - one texture sampler descriptor set (set 0, owned per
        // MdlDrawable) plus the pipeline-owned lights UBO set (set 1), and push
        // constants holding projection + view + model matrices (three mat4 = 192
        // bytes, vertex stage) for world-space per-pixel lighting in the shader.
        // ===========================================================================

        const auto textureBind = VkDescriptorSetLayoutBinding{
            //
            .binding = 0,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .descriptorCount = 1,
            .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
        };

        const auto textureDescSetCreateInfo = VkDescriptorSetLayoutCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
            .bindingCount = 1,
            .pBindings = &textureBind,
        };

        vkCreateDescriptorSetLayout( Context::instance().device(), &textureDescSetCreateInfo, nullptr,
                                     &_textureDescSetLayout );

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

        std::array<VkDescriptorSetLayout, 2> descSetLayouts{ _textureDescSetLayout, _lightsDescSetLayout };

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

        initLightsUbo();

        initLightsDescriptorSet();
    }

    [[nodiscard]] auto pipelineSescSetsLayout() const -> std::array<VkDescriptorSetLayout, 1> {
        //
        return { _textureDescSetLayout };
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
    // the PipelineForwardLight allocation pattern.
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
            log::fatal()( "PipelineMdl descriptor set allocation failed: {}", string_VkResult( err ) );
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
    VkDescriptorSetLayout _textureDescSetLayout{};

    VkDescriptorSetLayout _lightsDescSetLayout{ VK_NULL_HANDLE };

    VkDescriptorSet _lightsDescSet{ VK_NULL_HANDLE };

    VkBuffer _lightsBuffer{ VK_NULL_HANDLE };
    VmaAllocation _lightsAllocation{ VK_NULL_HANDLE };

    void* _lightsMapped{};
};

}  // namespace tire
