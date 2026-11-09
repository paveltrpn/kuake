
#include <array>
#include <exception>
#include <filesystem>

#include <vulkan/vulkan.h>
#include "vulkan/vulkan_core.h"
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

#include "context/context.h"

#include "ui/billboard.h"
#include "ui/label.h"

#include "ui.h"

import config;
import log;
import program;
import pipeline;
import vkresources;

namespace tire {

using namespace algebra;

QuadDrawBuffer::QuadDrawBuffer( size_t quadsCount )
    : _vBuf{ BufferObject{ quadsCount * VERTICIES_PER_QUAD * 3 * sizeof( float ) } }
    , _tBuf{ BufferObject{ quadsCount * VERTICIES_PER_QUAD * 2 * sizeof( float ) } }
    , _cBuf{ BufferObject{ quadsCount * VERTICIES_PER_QUAD * 4 * sizeof( float ) } } {
}

// ============================================================================
// =================== UiComponentVisitor =====================================
// ============================================================================

UiComponentVisitor::UiComponentVisitor( VkCommandBuffer cb, QuadDrawBuffer& labelBuffer,
                                        QuadDrawBuffer& billboardBuffer )
    : _cb{ cb }
    , _labelBuffer{ labelBuffer }
    , _billboardBuffer{ billboardBuffer } {
}

auto UiComponentVisitor::operator()( const tire::Label& item ) -> void {
    //
    dispath( item, _labelBuffer );
}

auto UiComponentVisitor::operator()( const tire::Billboard& item ) -> void {
    //
    dispath( item, _billboardBuffer );
}

// ============================================================================
// =================== UiVK ===================================================
// ============================================================================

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
        _testImage = std::make_shared<TextureImage>( basePath + "/assets/img_fonts/" + fontFile );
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
    for ( auto&& item : componentsList_ ) {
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

    // Pass viewport size.
    const auto v = std::array<float, 4>{ 48, 48, 48, 48 };
    vkCmdPushConstants( cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof( float ) * 4, &v );

    {
        // Pass disable texture flag.
        const auto f = std::array<uint32_t, 4>{ 0, 0, 0, 0 };
        vkCmdPushConstants( cb, _pipeline->layout(), VK_SHADER_STAGE_FRAGMENT_BIT, sizeof( float ) * 4,
                            sizeof( uint32_t ) * 4, &f );

        auto vbo = _billboardBuffers[frameId]._vBuf.deviceBuffer();
        auto tbo = _billboardBuffers[frameId]._tBuf.deviceBuffer();
        auto cbo = _billboardBuffers[frameId]._cBuf.deviceBuffer();

        std::array<VkBuffer, 3> vertexBuffers = { vbo, tbo, cbo };
        std::array<VkDeviceSize, 3> offsets = { 0, 0, 0 };

        vkCmdBindVertexBuffers( cb, 0, vertexBuffers.size(), vertexBuffers.data(), offsets.data() );

        vkCmdDraw( cb, _billboardBuffers[frameId]._primitievsCount, 3, 0, 0 );
    }

    {
        // Pass enable texture flag.
        const auto f = std::array<uint32_t, 4>{ 1, 0, 0, 0 };
        vkCmdPushConstants( cb, _pipeline->layout(), VK_SHADER_STAGE_FRAGMENT_BIT, sizeof( float ) * 4,
                            sizeof( uint32_t ) * 4, &f );

        auto vbo = _labelBuffers[frameId]._vBuf.deviceBuffer();
        auto tbo = _labelBuffers[frameId]._tBuf.deviceBuffer();
        auto cbo = _labelBuffers[frameId]._cBuf.deviceBuffer();

        std::array<VkBuffer, 3> vertexBuffers = { vbo, tbo, cbo };
        std::array<VkDeviceSize, 3> offsets = { 0, 0, 0 };

        vkCmdBindVertexBuffers( cb, 0, vertexBuffers.size(), vertexBuffers.data(), offsets.data() );

        vkCmdDraw( cb, _labelBuffers[frameId]._primitievsCount, 3, 0, 0 );
    }
}

auto UiVK::flush( uint32_t frameId ) -> void {
    //
    _labelBuffers[frameId]._primitievsCount = 0;
    _billboardBuffers[frameId]._primitievsCount = 0;
    componentsList_.clear();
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
        .imageView = _testImage->view(),
        .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
    };

    VkWriteDescriptorSet textureWrite = {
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