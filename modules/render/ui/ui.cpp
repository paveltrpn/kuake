module;

#include <array>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <variant>
#include <vector>

#include <vulkan/vulkan.h>
#include "vulkan/vulkan_core.h"
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

#define OUTPUT_QUADS_COUNT 128 * 2

export module render : uivk;

import : uigeometrybuffer;
import context;
import config;
import log;
import ui;
import program;
import pipeline;
import vkresources;

namespace tire {

// ============================================================================
// =================== UiComponentVisitor =====================================
// ============================================================================

export struct UiComponentVisitor final {
    UiComponentVisitor( VkCommandBuffer cb, UiGeometryBuffer& labelBuffer, UiGeometryBuffer& billboardBuffer );

    auto operator()( const tire::Label& item ) -> void;

    auto operator()( const tire::Billboard& item ) -> void;

    VkCommandBuffer _cb;

    UiGeometryBuffer& _labelBuffer;
    UiGeometryBuffer& _billboardBuffer;
};

UiComponentVisitor::UiComponentVisitor( VkCommandBuffer cb, UiGeometryBuffer& labelBuffer,
                                        UiGeometryBuffer& billboardBuffer )
    : _cb{ cb }
    , _labelBuffer{ labelBuffer }
    , _billboardBuffer{ billboardBuffer } {
}

auto UiComponentVisitor::operator()( const tire::Label& item ) -> void {
    //
    _labelBuffer.updateGeometry( item, _cb );
}

auto UiComponentVisitor::operator()( const tire::Billboard& item ) -> void {
    //
    _billboardBuffer.updateGeometry( item, _cb );
}

// ============================================================================
// =================== UiVK ===================================================
// ============================================================================

export struct UiVK final : tire::Ui {
    UiVK();
    ~UiVK();

    auto upload( const VkCommandBuffer cb, uint32_t frameId ) -> void;
    auto draw( const VkCommandBuffer cb, uint32_t frameId ) -> void;
    auto flush( uint32_t frameId ) -> void override;

private:
    auto initDescriptorSets() -> void;
    auto initTextureSmpler() -> void;

private:
    std::shared_ptr<PipelineUi> _pipeline{};

    // One geometry buffer set per frame in flight, indexed by frameId.
    // UI geometry is rebuilt each frame: the CPU writes staging data and
    // records copies while the GPU may still execute commands from previous
    // frames. Per-frame buffers keep each recorded frame's vertex data and
    // its baked-in vertex count valid until the frame slot is reused,
    // avoiding CPU/GPU data races without extra synchronization.
    std::vector<UiGeometryBuffer> _labelBuffers{};
    std::vector<UiGeometryBuffer> _billboardBuffers{};

    std::shared_ptr<tire::TextureImage> _fontImage;
    VkSampler _fontSampler{};
    VkDescriptorSet _fontDescSet{};
};

UiVK::UiVK() {
    //
    const auto framesCount = Context::instance().framesCount();

    _labelBuffers.reserve( framesCount );
    _billboardBuffers.reserve( framesCount );

    for ( uint32_t i{ 0 }; i < framesCount; ++i ) {
        _labelBuffers.emplace_back( OUTPUT_QUADS_COUNT );
        _billboardBuffers.emplace_back( OUTPUT_QUADS_COUNT );
    }

    const auto basePath = Config::instance().basePath().string();
    const auto fontFile = Config::instance().get<std::string>( "ui_font" );

    try {
        _fontImage = std::make_shared<TextureImage>( basePath + "/assets/fonts/" + fontFile );
    } catch ( std::exception& e ) {
        log::fatal()( "font image {}", e.what() );
    }

    _pipeline = std::make_shared<PipelineUi>();

    auto program = Program{ TextProgramSource( "ui" ) };
    _pipeline->buildPipeline( program );

    initTextureSmpler();
    initDescriptorSets();
}

UiVK::~UiVK() {
    vkDestroySampler( Context::instance().device(), _fontSampler, nullptr );
}

auto UiVK::upload( const VkCommandBuffer cb, uint32_t frameId ) -> void {
    //
    for ( auto&& item : _componentsList ) {
        std::visit( UiComponentVisitor{ cb, _labelBuffers[frameId], _billboardBuffers[frameId] }, item );
    }
}

auto UiVK::draw( const VkCommandBuffer cb, uint32_t frameId ) -> void {
    vkCmdBindPipeline( cb, VK_PIPELINE_BIND_POINT_GRAPHICS, _pipeline->pipeline() );

    // =================================================================================

    std::array<VkDescriptorSet, 1> setsToBind{ _fontDescSet };
    vkCmdBindDescriptorSets( cb, VK_PIPELINE_BIND_POINT_GRAPHICS, _pipeline->layout(), 0, 1, setsToBind.data(), 0,
                             nullptr );

    // =================================================================================

    // Pass viewport size. vec4 - aka "view".
    const auto v = std::array<float, 4>{ 48, 48, 48, 48 };
    vkCmdPushConstants( cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof( float ) * 4, &v );

    {
        // Pass disable texture flag.
        const auto f = std::array<uint32_t, 4>{ 0, 0, 0, 0 };
        vkCmdPushConstants( cb, _pipeline->layout(), VK_SHADER_STAGE_FRAGMENT_BIT, sizeof( float ) * 4,
                            sizeof( uint32_t ) * 4, &f );

        const auto vertexBuffers = _billboardBuffers[frameId].deviceBuffers();
        const auto offsets = std::array<VkDeviceSize, 3>{ 0, 0, 0 };

        vkCmdBindVertexBuffers( cb, 0, vertexBuffers.size(), vertexBuffers.data(), offsets.data() );

        vkCmdDraw( cb, _billboardBuffers[frameId].verticesCount(), 3, 0, 0 );
    }

    {
        // Pass enable texture flag.
        const auto f = std::array<uint32_t, 4>{ 1, 0, 0, 0 };
        vkCmdPushConstants( cb, _pipeline->layout(), VK_SHADER_STAGE_FRAGMENT_BIT, sizeof( float ) * 4,
                            sizeof( uint32_t ) * 4, &f );

        const auto vertexBuffers = _labelBuffers[frameId].deviceBuffers();
        const auto offsets = std::array<VkDeviceSize, 3>{ 0, 0, 0 };

        vkCmdBindVertexBuffers( cb, 0, vertexBuffers.size(), vertexBuffers.data(), offsets.data() );

        vkCmdDraw( cb, _labelBuffers[frameId].verticesCount(), 3, 0, 0 );
    }
}

auto UiVK::flush( uint32_t frameId ) -> void {
    //
    _labelBuffers[frameId].reset();
    _billboardBuffers[frameId].reset();
    _componentsList.clear();
}

auto UiVK::initDescriptorSets() -> void {
    auto pipelineDescSetLayouts = _pipeline->pipelineSescSetsLayout();

    // Write to the texture descriptor set.
    auto texDescSetLayout = pipelineDescSetLayouts[0];
    const auto texallocInfo = VkDescriptorSetAllocateInfo{
        //
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .pNext = nullptr,
        .descriptorPool = Context::instance().descriptorPool(),
        .descriptorSetCount = 1,
        .pSetLayouts = &texDescSetLayout,
    };

    {
        const auto err = vkAllocateDescriptorSets( Context::instance().device(), &texallocInfo, &_fontDescSet );
        if ( err != VK_SUCCESS ) {
            log::fatal()( "error while allocating descriptorSets {}", string_VkResult( err ) );
        }
    }

    const auto textureImageDescInfo = VkDescriptorImageInfo{
        //
        .sampler = _fontSampler,
        .imageView = _fontImage->view(),
        .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
    };

    const auto textureWrite = VkWriteDescriptorSet{
        //
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .pNext = nullptr,
        .dstSet = _fontDescSet,
        .dstBinding = 0,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .pImageInfo = &textureImageDescInfo,
        .pBufferInfo = nullptr,
    };

    vkUpdateDescriptorSets( Context::instance().device(), 1, &textureWrite, 0, nullptr );
}

auto UiVK::initTextureSmpler() -> void {
    const auto info = VkSamplerCreateInfo{
        //
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .pNext = nullptr,
        .magFilter = VK_FILTER_LINEAR,
        .minFilter = VK_FILTER_LINEAR,
        .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT,
        .mipLodBias = 0.0f,
        .minLod = 0.0f,
        .maxLod = VK_LOD_CLAMP_NONE,
    };

    vkCreateSampler( Context::instance().device(), &info, nullptr, &_fontSampler );
}

}  // namespace tire
