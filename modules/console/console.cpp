module;

#include <array>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <forward_list>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include <vulkan/vulkan.h>
#include "vulkan/vulkan_core.h"
#include <vulkan/vk_enum_string_helper.h>

export module console : console;

import algebra;
import context;
import engcontrol;
import image;
import log;
import program;
import pipeline;
import vkresources;

import : consoledata;
import : consolerender;
import : label;
import : billboard;
import : uicomponentvisitor;
import : uigeometrybuffer;

namespace tire {

export enum ConsolePagesList : int {
    CONSOLE,
    PAGE_1,
    PAGE_2,
    // More pages...
    BLANK
};

export enum ConsolePageTransitionState : int {
    //
    IDLE,
    START,
    PENDING,
    FINISHED
};

using UiComponent = std::variant<Label, Billboard>;

// ============================================================================
// =================== UiPushConstants ========================================
// ============================================================================

// Packed ui push constant block sourced by both per-stage vkCmdPushConstants
// calls: vertex stage reads _view, fragment stage reads _textureFlag.
struct UiPushConstants {
    std::array<float, 4> _view{};
    std::array<int32_t, 4> _textureFlag{};
};

enum class TextureUsage {
    //
    DISABLED,
    ENABLED
};

// ============================================================================
// =================== Console ================================================
// ============================================================================

export struct Console
    : ConsoleData
    , ConsoleRender {
    Console() {
        //
        const auto framesCount = Context::instance().framesCount();

        _labelBuffers.reserve( framesCount );
        _billboardBuffers.reserve( framesCount );

        for ( uint32_t i{ 0 }; i < framesCount; ++i ) {
            _labelBuffers.emplace_back( kOutputQuadsCount );
            _billboardBuffers.emplace_back( kOutputQuadsCount );
        }

        const auto basePath = EngControl::basePath().string();
        const auto fontFile = EngControl::cvar()->_scr_uifont._string;

        try {
            _fontImage = std::make_shared<TextureImage>( Image{ basePath + "/assets/fonts/" + fontFile } );
        } catch ( std::exception& e ) {
            log::fatal()( "font image {}", e.what() );
        }

        _pipeline = std::make_shared<PipelineUi>();

        auto program = Program{ TextProgramSource( "ui" ) };
        _pipeline->buildPipeline( program );

        initTextureSmpler();
        initDescriptorSets();
    }

    Console( const Console& other ) = delete;
    Console( Console&& other ) = delete;

    auto operator=( const Console& other ) -> Console& = delete;
    auto operator=( Console&& other ) -> Console& = delete;

    ~Console() override {
        //
        vkDestroySampler( Context::instance().device(), _fontSampler, nullptr );
    }

    auto frameData( float frameDuration ) -> void override {
        //
        _frameDuration = frameDuration;
    }

    auto cameraPosData( algebra::vector3f pos ) -> void override {
        //
        _cameraPos = pos;
    }

    auto cameraAnglesData( float azimuth, float elevation ) -> void override {
        //
        _cameraAngles = algebra::vector2f{ azimuth, elevation };
    }

    auto eyeVectorData( algebra::vector3f eye ) -> void override {
        //
        _eyeVector = eye;
    }

    // Rebuilds the ui component list from the data provided this frame.
    auto update( int page ) -> void {
        //
        constexpr float kCubeParamLabelPosY{ 39.0f };
        constexpr float kCubeParamLabelPosX{ 11.0f };
        constexpr float kStringGap{ 3.2f };

        float pageOffset{};
        ConsolePageTransitionState pageTransition{};

        if ( page != _activePage ) {
            pageTransition = ConsolePageTransitionState::PENDING;
        }

        switch ( pageTransition ) {
            case ConsolePageTransitionState::IDLE: {
                break;
            }
            case ConsolePageTransitionState::START: {
                break;
            }
            case ConsolePageTransitionState::PENDING: {
                break;
            }
            case ConsolePageTransitionState::FINISHED: {
                _activePage = page;
                pageTransition = ConsolePageTransitionState::IDLE;
                break;
            }
        }

        // Console page.
        {
            const auto page = ConsolePagesList::CONSOLE;
            createBillboard( kCubeParamLabelPosX - 1.5f, kCubeParamLabelPosY + 1.5f, 30.0f, kStringGap * 5.0f, 0.0f );
        }

        // PAGE_1: frame and camera
        {
            const auto page = ConsolePagesList::PAGE_1;
            createLabel( kCubeParamLabelPosX, kCubeParamLabelPosY - kStringGap * 0.0f,
                         std::format( "pos: {:.1f} {:.1f} {:.1f}", _cameraPos.x(), _cameraPos.y(), _cameraPos.z() ) );

            createLabel( kCubeParamLabelPosX, kCubeParamLabelPosY - kStringGap * 1.0f,
                         std::format( "look: {:.1f} {:.1f} {:.1f}", _eyeVector.x(), _eyeVector.y(), _eyeVector.z() ) );

            createLabel( kCubeParamLabelPosX, kCubeParamLabelPosY - kStringGap * 2.0f,
                         std::format( "az: {:.1f} el: {:.1f}", _cameraAngles.x(), _cameraAngles.y() ) );

            createLabel( kCubeParamLabelPosX, kCubeParamLabelPosY - kStringGap * 3.0f,
                         std::format( "frame duration: {:.3f}", _frameDuration ) );

            createBillboard( kCubeParamLabelPosX - 1.5f, kCubeParamLabelPosY + 1.5f, 30.0f, kStringGap * 5.0f, 0.0f );
        }
    }

    auto uploadCmd( const VkCommandBuffer cb, uint32_t frameId ) -> void override {
        //
        for ( auto&& item : _componentsList ) {
            std::visit( UiComponentVisitor{ cb, _labelBuffers[frameId], _billboardBuffers[frameId] }, item );
        }
    }

    auto drawCmd( const VkCommandBuffer cb, uint32_t frameId ) -> void override {
        vkCmdBindPipeline( cb, VK_PIPELINE_BIND_POINT_GRAPHICS, _pipeline->pipeline() );

        // =================================================================================

        std::array<VkDescriptorSet, 1> setsToBind{ _fontDescSet };
        vkCmdBindDescriptorSets( cb, VK_PIPELINE_BIND_POINT_GRAPHICS, _pipeline->layout(), 0, 1, setsToBind.data(), 0,
                                 nullptr );

        // =================================================================================

        {
            setTextureUsage( TextureUsage::DISABLED );
            pushConstants( cb );

            const auto vertexBuffers = _billboardBuffers[frameId].deviceBuffers();
            const auto offsets = _billboardBuffers[frameId].deviceOffsets();

            vkCmdBindVertexBuffers( cb, 0, vertexBuffers.size(), vertexBuffers.data(), offsets.data() );

            vkCmdDraw( cb, _billboardBuffers[frameId].verticesCount(), 3, 0, 0 );
        }

        {
            setTextureUsage( TextureUsage::ENABLED );
            pushConstants( cb );

            const auto vertexBuffers = _labelBuffers[frameId].deviceBuffers();
            const auto offsets = _labelBuffers[frameId].deviceOffsets();

            vkCmdBindVertexBuffers( cb, 0, vertexBuffers.size(), vertexBuffers.data(), offsets.data() );

            vkCmdDraw( cb, _labelBuffers[frameId].verticesCount(), 3, 0, 0 );
        }
    }

    auto flush( uint32_t frameId ) -> void override {
        //
        _labelBuffers[frameId].reset();
        _billboardBuffers[frameId].reset();
        _componentsList.clear();
    }

    auto setViewportSize( float width, float height ) -> void {
        //
        _viewportSize = algebra::vector2f{ width, height };
    }

    [[nodiscard]]
    auto viewportSize() const -> algebra::vector2f {
        //
        return _viewportSize;
    }

    auto setTextureUsage( TextureUsage usage ) -> void {
        //
        _textureUsage = usage;
    }

    [[nodiscard]]
    auto textureUsage() const -> TextureUsage {
        //
        return _textureUsage;
    }

protected:
    std::forward_list<UiComponent> _componentsList{};

private:
    // Builds a text label with the standard ui font settings and appends it
    // to the component list.
    auto createLabel( float px, float py, const std::string& msg ) -> void {
        //
        auto l = Label{};

        l.setColor( { "white" } );
        l.setGlyphGap( 0.1f );
        l.setPos( px, py );
        l.draw( msg );

        _componentsList.emplace_front( std::move( l ) );
    }

    // Builds a background billboard with the standard ui color and appends it
    // to the component list.
    auto createBillboard( float px, float py, float sx, float sy, float z ) -> void {
        //
        auto b = Billboard{};

        b.setPos( px, py );
        b.setSize( sx, sy );
        b.setZ( z );
        b.setColor( { "#b852ac33" } );
        b.draw();

        _componentsList.emplace_front( std::move( b ) );
    }

    auto initDescriptorSets() -> void {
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

    auto initTextureSmpler() -> void {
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

    // Packs the current viewport size and texture usage into one push
    // constant block and issues the two per-stage pushes expected by the
    // pipeline layout ranges.
    auto pushConstants( const VkCommandBuffer cb ) -> void {
        //
        const auto data = UiPushConstants{
            //
            ._view = { _viewportSize.x(), _viewportSize.y(), _viewportSize.x(), _viewportSize.y() },
            ._textureFlag = { static_cast<int32_t>( _textureUsage ), 0, 0, 0 },
        };

        vkCmdPushConstants( cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof( float ) * 4,
                            data._view.data() );

        vkCmdPushConstants( cb, _pipeline->layout(), VK_SHADER_STAGE_FRAGMENT_BIT, sizeof( float ) * 4,
                            sizeof( int32_t ) * 4, data._textureFlag.data() );
    }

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

    algebra::vector2f _viewportSize{ 48.0f, 48.0f };
    TextureUsage _textureUsage{ TextureUsage::DISABLED };

    // 0 - console commands panel page.
    int _activePage{ 1 };
    int _prevPage{ 1 };
    int _nextPage{ -1 };

private:
    static constexpr int kOutputQuadsCount{ 128 * 2 };
};

}  // namespace tire
