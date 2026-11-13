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

#define VERTICIES_PER_QUAD 6
#define OUTPUT_QUADS_COUNT 128 * 2

export module render : uivk;

import context;
import config;
import log;
import ui;
import program;
import pipeline;
import vkresources;

namespace tire {

// ============================================================================
// =================== QuadDrawBuffer =========================================
// ============================================================================

export struct QuadDrawBuffer final {
    QuadDrawBuffer( size_t quadsCount );

    BufferObject _vBuf;
    BufferObject _tBuf;
    BufferObject _cBuf;

    uint32_t _primitievsCount{};
};

QuadDrawBuffer::QuadDrawBuffer( size_t quadsCount )
    : _vBuf{ BufferObject{ quadsCount * VERTICIES_PER_QUAD * 3 * sizeof( float ) } }
    , _tBuf{ BufferObject{ quadsCount * VERTICIES_PER_QUAD * 2 * sizeof( float ) } }
    , _cBuf{ BufferObject{ quadsCount * VERTICIES_PER_QUAD * 4 * sizeof( float ) } } {
}

// ============================================================================
// =================== UiComponentVisitor =====================================
// ============================================================================

export struct UiComponentVisitor final {
    UiComponentVisitor( VkCommandBuffer cb, QuadDrawBuffer& labelBuffer, QuadDrawBuffer& billboardBuffer );

    auto operator()( const tire::Label& item ) -> void;

    auto operator()( const tire::Billboard& item ) -> void;

    template <typename T>
    auto dispath( const T& item, QuadDrawBuffer& buffer ) -> void {
        const auto vOffset = buffer._primitievsCount * 3 * sizeof( float );
        const auto tOffset = buffer._primitievsCount * 2 * sizeof( float );
        const auto cOffset = buffer._primitievsCount * 4 * sizeof( float );

        const auto vDataPtr = reinterpret_cast<const void*>( item.verteciesData() );
        buffer._vBuf.fillBuffer( vDataPtr, item.bufferVerticesSize(), vOffset );

        const auto tDataPtr = reinterpret_cast<const void*>( item.texcrdsData() );
        buffer._tBuf.fillBuffer( tDataPtr, item.bufferTexcrdsSize(), tOffset );

        const auto cDataPtr = reinterpret_cast<const void*>( item.clrsData() );
        buffer._cBuf.fillBuffer( cDataPtr, item.bufferVertclrsSize(), cOffset );

        VkBufferCopy copyVrt{
            //
            .srcOffset = vOffset,
            .dstOffset = vOffset,
            .size = item.bufferVerticesSize(),
        };

        vkCmdCopyBuffer( _cb, buffer._vBuf.stagingBuffer(), buffer._vBuf.deviceBuffer(), 1, &copyVrt );

        VkBufferCopy copyTxc{
            //
            .srcOffset = tOffset,
            .dstOffset = tOffset,
            .size = item.bufferTexcrdsSize(),
        };

        vkCmdCopyBuffer( _cb, buffer._tBuf.stagingBuffer(), buffer._tBuf.deviceBuffer(), 1, &copyTxc );

        VkBufferCopy copyClrs{
            //
            .srcOffset = cOffset,
            .dstOffset = cOffset,
            .size = item.bufferVertclrsSize(),
        };

        vkCmdCopyBuffer( _cb, buffer._cBuf.stagingBuffer(), buffer._cBuf.deviceBuffer(), 1, &copyClrs );

        buffer._primitievsCount += item.lettersCount() * VERTICIES_PER_QUAD;
    }

    VkCommandBuffer _cb;

    QuadDrawBuffer& _labelBuffer;
    QuadDrawBuffer& _billboardBuffer;
};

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

    std::vector<QuadDrawBuffer> _labelBuffers{};
    std::vector<QuadDrawBuffer> _billboardBuffers{};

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

        const auto vbo = _billboardBuffers[frameId]._vBuf.deviceBuffer();
        const auto tbo = _billboardBuffers[frameId]._tBuf.deviceBuffer();
        const auto cbo = _billboardBuffers[frameId]._cBuf.deviceBuffer();

        const auto vertexBuffers = std::array<VkBuffer, 3>{ vbo, tbo, cbo };
        const auto offsets = std::array<VkDeviceSize, 3>{ 0, 0, 0 };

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

        const auto vertexBuffers = std::array<VkBuffer, 3>{ vbo, tbo, cbo };
        const auto offsets = std::array<VkDeviceSize, 3>{ 0, 0, 0 };

        vkCmdBindVertexBuffers( cb, 0, vertexBuffers.size(), vertexBuffers.data(), offsets.data() );

        vkCmdDraw( cb, _labelBuffers[frameId]._primitievsCount, 3, 0, 0 );
    }
}

auto UiVK::flush( uint32_t frameId ) -> void {
    //
    _labelBuffers[frameId]._primitievsCount = 0;
    _billboardBuffers[frameId]._primitievsCount = 0;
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
