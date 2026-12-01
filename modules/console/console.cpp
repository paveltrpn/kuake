module;

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <forward_list>
#include <memory>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include <ranges>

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
    BLANK,
    AFTER_LAST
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

// Packed ui push constant block sourced by two sub-range vkCmdPushConstants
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
            log::fatal( "font image {}", e.what() );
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

    auto keepaliveData( size_t count, float lastTime ) -> void override {
        //
        _keepaliveCount = count;
        _keepaliveLastTime = lastTime;
    }

    auto snapshotData( bool valid, uint32_t sequence, float serverTime, algebra::vector3f origin,
                       algebra::vector3f velocity, algebra::vector3f viewAngles ) -> void override {
        //
        _snapshotValid = valid;
        _snapshotSequence = sequence;
        _snapshotServerTime = serverTime;
        _snapshotOrigin = origin;
        _snapshotVelocity = velocity;
        _snapshotViewAngles = viewAngles;
    }

    // Rebuilds the ui component list from the data provided this frame.
    auto update() -> void {
        //

        // Vertical offset of a page slot relative to the active page.
        const auto pageOffsetY = [this]( int page ) -> float {
            //
            return static_cast<float>( _activePage - page ) * kPageHeight + _pageScrollOffset;
        };

        switch ( _pageTransition ) {
            case ConsolePageTransitionState::IDLE: {
                break;
            }
            case ConsolePageTransitionState::START: {
                _pageProgress = 0.0f;
                _pageTransition = ConsolePageTransitionState::PENDING;

                break;
            }
            case ConsolePageTransitionState::PENDING: {
                _pageProgress += _frameDuration / kPageTransitionDuration;

                if ( _pageProgress >= 1.0f ) {
                    _pageProgress = 1.0f;
                    _pageTransition = ConsolePageTransitionState::FINISHED;
                }

                _pageScrollOffset = static_cast<float>( _nextPage - _activePage ) * kPageHeight * _pageProgress;

                break;
            }
            case ConsolePageTransitionState::FINISHED: {
                _activePage = _nextPage;
                _nextPage = -1;
                _pageProgress = 0.0f;
                _pageScrollOffset = 0.0f;
                _pageTransition = ConsolePageTransitionState::IDLE;

                break;
            }
        }

        const auto z = 0.0f;
        const auto backdropColor = Colorf{ "#b852ac33" };

        // Console page.
        {
            const auto pageOffset = pageOffsetY( ConsolePagesList::CONSOLE );

            const auto consoleWidth = _viewportSize.x() * 2.0f;
            const auto consoleHeight = _viewportSize.y() * 2.0f / 3.0f;

            constexpr float kConsoleLabelMargin{ 2.0f };
            constexpr float kConsoleLineHeight{ 3.2f };

            const auto promptPosY = ( _viewportSize.y() - consoleHeight ) + kConsoleLabelMargin * 2.0f + pageOffset;

            // Backlog lines are bounded by the typed input character cap and
            // therefore stay below the label fixed quad limit. Newest line is
            // rendered closest to the prompt.
            const auto rv = _consoleBacklog | std::views::reverse;
            for ( size_t i{ 0 }; const auto& line : rv ) {
                const auto x = -_viewportSize.x() + kConsoleLabelMargin * 0.5f;
                const auto y = promptPosY + kConsoleLineHeight * static_cast<float>( i + 1 );
                createLabel( x, y, z, line, d_glyphStyleConsole );
                ++i;
            }

            {
                const auto x = -_viewportSize.x() + kConsoleLabelMargin * 0.5f;
                const auto text = std::format( ":]{}", consoleString() );
                createLabel( x, promptPosY, z, text, d_glyphStyleConsole );
            }

            {
                const auto x = -_viewportSize.x();
                const auto y = _viewportSize.y() + pageOffset;
                createBillboard( x, y, consoleWidth, consoleHeight, z, backdropColor );
            }
        }

        // PAGE_1: frame and camera.
        {
            const auto pageOffset = pageOffsetY( ConsolePagesList::PAGE_1 );

            constexpr float blockPosX{ 16.0f };
            constexpr float blockPosY{ 44.0f };
            constexpr float stringGap{ 2.8f };

            auto lines{ 0 };
            {
                const auto x = blockPosX;
                const auto y = blockPosY - stringGap * static_cast<float>( lines ) + pageOffset;
                const auto text =
                    std::format( "pos: {:.1f} {:.1f} {:.1f}", _cameraPos.x(), _cameraPos.y(), _cameraPos.z() );
                createLabel( x, y, z, text, d_glyphStyleConsole );
                ++lines;
            }

            {
                const auto x = blockPosX;
                const auto y = blockPosY - stringGap * static_cast<float>( lines ) + pageOffset;
                const auto text =
                    std::format( "look: {:.1f} {:.1f} {:.1f}", _eyeVector.x(), _eyeVector.y(), _eyeVector.z() );
                createLabel( x, y, z, text, d_glyphStyleConsole );
                ++lines;
            }

            {
                const auto x = blockPosX;
                const auto y = blockPosY - stringGap * static_cast<float>( lines ) + pageOffset;
                const auto text = std::format( "az: {:.1f} el: {:.1f}", _cameraAngles.x(), _cameraAngles.y() );
                createLabel( x, y, z, text, d_glyphStyleConsole );
                ++lines;
            }

            {
                const auto x = blockPosX;
                const auto y = blockPosY - stringGap * static_cast<float>( lines ) + pageOffset;
                const auto text = std::format( "frame duration: {:.3f}", _frameDuration );
                createLabel( x, y, z, text, d_glyphStyleConsole );
                ++lines;
            }

            {
                const auto x = blockPosX - ( stringGap / 2.0f );
                const auto y = blockPosY + ( stringGap / 2.0f ) + pageOffset;
                const auto width = 30.0f;
                const auto height = ( stringGap * static_cast<float>( ++lines ) );
                createBillboard( x, y, width, height, z, backdropColor );
            }

            {
                constexpr float blockPosX{ -43.2f };
                constexpr float blockPosY{ 44.0f };
                constexpr float stringGap{ 2.8f };

                auto lines{ 0 };
                {
                    const auto x = blockPosX;
                    const auto y = blockPosY - stringGap * static_cast<float>( lines ) + pageOffset;
                    createLabel( x, y, z, "KEEPALIVE", d_glyphStyleConsole );
                    ++lines;
                }

                {
                    const auto x = blockPosX;
                    const auto y = blockPosY - stringGap * static_cast<float>( lines ) + pageOffset;
                    const auto text = std::format( "count = {}", _keepaliveCount );
                    createLabel( x, y, z, text, d_glyphStyleConsole );
                    ++lines;
                }

                {
                    const auto x = blockPosX;
                    const auto y = blockPosY - stringGap * static_cast<float>( lines ) + pageOffset;
                    const auto text = std::format( "last time = {:.3f}", _keepaliveLastTime );
                    createLabel( x, y, z, text, d_glyphStyleConsole );
                    ++lines;
                }

                {
                    const auto x = blockPosX - ( stringGap / 2.0f );
                    const auto y = blockPosY + ( stringGap / 2.0f ) + pageOffset;
                    const auto width = 30.0f;
                    const auto height = ( stringGap * static_cast<float>( ++lines ) );
                    createBillboard( x, y, width, height, z, backdropColor );
                }
            }

            {
                constexpr float blockPosX{ -43.2f };
                constexpr float blockPosY{ 32.0f };
                constexpr float stringGap{ 2.8f };

                auto lines{ 0 };
                {
                    const auto x = blockPosX;
                    const auto y = blockPosY - stringGap * static_cast<float>( lines ) + pageOffset;
                    createLabel( x, y, z, "LAST SNAPSHOT", d_glyphStyleConsole );
                    ++lines;
                }

                if ( !_snapshotValid ) {
                    const auto x = blockPosX;
                    const auto y = blockPosY - stringGap * static_cast<float>( lines ) + pageOffset;
                    createLabel( x, y, z, "none", d_glyphStyleConsole );
                    ++lines;
                } else {
                    {
                        const auto x = blockPosX;
                        const auto y = blockPosY - stringGap * static_cast<float>( lines ) + pageOffset;
                        const auto text = std::format( "seq = {}", _snapshotSequence );
                        createLabel( x, y, z, text, d_glyphStyleConsole );
                        ++lines;
                    }

                    {
                        const auto x = blockPosX;
                        const auto y = blockPosY - stringGap * static_cast<float>( lines ) + pageOffset;
                        const auto text = std::format( "time = {:.3f}", _snapshotServerTime );
                        createLabel( x, y, z, text, d_glyphStyleConsole );
                        ++lines;
                    }

                    {
                        const auto x = blockPosX;
                        const auto y = blockPosY - stringGap * static_cast<float>( lines ) + pageOffset;
                        const auto text = std::format( "origin = {:.1f} {:.1f} {:.1f}", _snapshotOrigin.x(),
                                                       _snapshotOrigin.y(), _snapshotOrigin.z() );
                        createLabel( x, y, z, text, d_glyphStyleConsole );
                        ++lines;
                    }

                    {
                        const auto x = blockPosX;
                        const auto y = blockPosY - stringGap * static_cast<float>( lines ) + pageOffset;
                        const auto text = std::format( "vel = {:.1f} {:.1f} {:.1f}", _snapshotVelocity.x(),
                                                       _snapshotVelocity.y(), _snapshotVelocity.z() );
                        createLabel( x, y, z, text, d_glyphStyleConsole );
                        ++lines;
                    }

                    {
                        const auto x = blockPosX;
                        const auto y = blockPosY - stringGap * static_cast<float>( lines ) + pageOffset;
                        const auto text = std::format( "angles = {:.1f} {:.1f} {:.1f}", _snapshotViewAngles.x(),
                                                       _snapshotViewAngles.y(), _snapshotViewAngles.z() );
                        createLabel( x, y, z, text, d_glyphStyleConsole );
                        ++lines;
                    }
                }

                {
                    const auto x = blockPosX - ( stringGap / 2.0f );
                    const auto y = blockPosY + ( stringGap / 2.0f ) + pageOffset;
                    const auto width = 30.0f;
                    const auto height = ( stringGap * static_cast<float>( ++lines ) );
                    createBillboard( x, y, width, height, z, backdropColor );
                }
            }
        }

        // PAGE_2: placeholder labels.
        {
            const auto pageOffset = pageOffsetY( ConsolePagesList::PAGE_2 );

            {
                constexpr float blockPosX{ -44.0f };
                constexpr float blockPosY{ 44.0f };
                constexpr float stringGap{ 3.2f };

                auto lines{ 0 };
                {
                    const auto x = blockPosX;
                    const auto y = blockPosY - stringGap * 0.0f + pageOffset;
                    createLabel( x, y, z, "page 2", d_glyphStyleConsole );
                    ++lines;
                }

                {
                    const auto x = blockPosX;
                    const auto y = blockPosY - stringGap * 1.0f + pageOffset;
                    createLabel( x, y, z, "placeholder", d_glyphStyleConsole );
                    ++lines;
                }

                {
                    const auto x = blockPosX - ( stringGap / 2.0f );
                    const auto y = blockPosY + ( stringGap / 2.0f ) + pageOffset;
                    const auto width = 30.0f;
                    const auto height = ( stringGap * static_cast<float>( ++lines ) );
                    createBillboard( x, y, width, height, z, backdropColor );
                }
            }

            {
                constexpr float blockPosX{ -44.0f };
                constexpr float blockPosY{ 22.0f };
                constexpr float stringGap{ 3.2f };

                auto lines{ 0 };
                {
                    const auto x = blockPosX;
                    const auto y = blockPosY - stringGap * 0.0f + pageOffset;
                    createLabel( x, y, z, "page 2", d_glyphStyleConsole );
                    ++lines;
                }

                {
                    const auto x = blockPosX;
                    const auto y = blockPosY - stringGap * 1.0f + pageOffset;
                    createLabel( x, y, z, "placeholder", d_glyphStyleConsole );
                    ++lines;
                }

                {
                    const auto x = blockPosX - ( stringGap / 2.0f );
                    const auto y = blockPosY + ( stringGap / 2.0f ) + pageOffset;
                    const auto width = 30.0f;
                    const auto height = ( stringGap * static_cast<float>( ++lines ) );
                    createBillboard( x, y, width, height, z, backdropColor );
                }
            }
        }

        // BLANK: most bottom page.
        {
            const auto pageOffset = pageOffsetY( ConsolePagesList::BLANK );

            {
                constexpr float blockPosX{ 26.0f };
                constexpr float blockPosY{ 44.0f };
                constexpr float stringGap{ 2.8f };

                auto lines{ 0 };
                {
                    const auto x = blockPosX;
                    const auto y = blockPosY - stringGap * static_cast<float>( lines ) + pageOffset;
                    createLabel( x, y, z, "BLANK", d_glyphStyleConsole );
                    ++lines;
                }

                {
                    const auto x = blockPosX - ( stringGap / 2.0f );
                    const auto y = blockPosY + ( stringGap / 2.0f ) + pageOffset;
                    const auto width = 16.0f;
                    const auto height = stringGap * static_cast<float>( ++lines );
                    createBillboard( x, y, width, height, z, backdropColor );
                }
            }
        }
    }

    auto createBlock( float x, float y, float width, ConsolePagesList page, std::span<std::string_view> lines )
        -> void {
        //
    }

    [[nodiscard]]
    auto activePage() const -> ConsolePagesList {
        //
        return static_cast<ConsolePagesList>( _activePage );
    }

    // Requests a transition to the next page when the console is idle.
    auto nextPage() -> ConsolePagesList {
        const auto target = _activePage + 1;
        if ( target > ( static_cast<int>( ConsolePagesList::AFTER_LAST ) - 1 ) ) {
            return static_cast<ConsolePagesList>( _activePage );
        }
        requestPage( target );

        return static_cast<ConsolePagesList>( target );
    }

    // Requests a transition to the previous page when the console is idle.
    auto prevPage() -> ConsolePagesList {
        const auto target = _activePage - 1;
        if ( target < static_cast<int>( ConsolePagesList::CONSOLE ) ) {
            return static_cast<ConsolePagesList>( _activePage );
        }
        requestPage( target );

        return static_cast<ConsolePagesList>( target );
    }

    // Toggles between the console page and the page it was opened from.
    auto toggleConsolePage() -> ConsolePagesList {
        if ( _activePage != static_cast<int>( ConsolePagesList::CONSOLE ) ) {
            requestPage( static_cast<int>( ConsolePagesList::CONSOLE ) );
            return ConsolePagesList::CONSOLE;
        }

        auto target = _prevPage;
        if ( ( target <= static_cast<int>( ConsolePagesList::CONSOLE ) ) ||
             ( target > ( static_cast<int>( ConsolePagesList::AFTER_LAST ) - 1 ) ) ) {
            target = static_cast<int>( ConsolePagesList::PAGE_1 );
        }
        requestPage( target );

        return static_cast<ConsolePagesList>( target );
    }

    // Appends a printable ascii character to the console input string.
    auto consoleAddChar( char c ) -> void {
        if ( ( c < 32 ) || ( c > 126 ) ) {
            return;
        }

        if ( _consoleString.size() >= kConsoleInputMaxChars ) {
            return;
        }

        _consoleString.push_back( c );
    }

    // Removes the last character of the console input string.
    auto consoleBackspace() -> void {
        if ( _consoleString.empty() ) {
            return;
        }

        _consoleString.pop_back();
    }

    // Pushes the typed line into the engcontrol command buffer, executes it
    // and clears the input string. An empty line is a no-op.
    auto consoleSubmitLine() -> void {
        if ( _consoleString.empty() ) {
            return;
        }

        auto line = std::string{};

        for ( const auto c : _consoleString ) {
            line.push_back( c );
        }

        EngControl::addText( line + "\n" );
        EngControl::execute();

        _consoleBacklog.push_back( line );

        // Only one line is pushed per submit, so a single cap check is enough.
        if ( _consoleBacklog.size() > kConsoleBacklogMaxLines ) {
            _consoleBacklog.erase( _consoleBacklog.begin() );
        }

        _consoleString.clear();
    }

    // Returns the typed console input string for display.
    [[nodiscard]]
    auto consoleString() const -> std::string {
        //
        // TODO: preallocate some string instead a per frame conversion.
        return std::string{ _consoleString.begin(), _consoleString.end() };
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
    // Builds a text label with the given glyph style and color and appends it
    // to the component list.
    auto createLabel( float px, float py, float z, const std::string& msg, const GlyphStyle& style ) -> void {
        auto l = Label{};

        // Applied after the style so the explicit color wins.
        l.setGlyphStyle( style );
        l.setPos( px, py );
        l.setZ( z );
        l.draw( msg );

        _componentsList.emplace_front( std::move( l ) );
    }

    // Builds a background billboard with the given color and appends it
    // to the component list.
    auto createBillboard( float px, float py, float sx, float sy, float z, const Colorf& color ) -> void {
        auto b = Billboard{};

        b.setPos( px, py );
        b.setSize( sx, sy );
        b.setZ( z );
        b.setColor( color );
        b.draw();

        _componentsList.emplace_front( std::move( b ) );
    }

    // Starts a page transition to the target page when the console is idle.
    auto requestPage( int target ) -> void {
        if ( _pageTransition != ConsolePageTransitionState::IDLE ) {
            return;
        }

        _prevPage = _activePage;
        _nextPage = target;
        _pageTransition = ConsolePageTransitionState::START;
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
                log::fatal( "error while allocating descriptorSets {}", string_VkResult( err ) );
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
    // constant block and issues two sub-range pushes into the single merged
    // vertex and fragment range of the pipeline layout.
    auto pushConstants( const VkCommandBuffer cb ) -> void {
        //
        const auto data = UiPushConstants{
            //
            ._view = { _viewportSize.x(), _viewportSize.y(), _viewportSize.x(), _viewportSize.y() },
            ._textureFlag = { static_cast<int32_t>( _textureUsage ), 0, 0, 0 },
        };

        vkCmdPushConstants( cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                            sizeof( float ) * 4, data._view.data() );

        vkCmdPushConstants( cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                            sizeof( float ) * 4, sizeof( int32_t ) * 4, data._textureFlag.data() );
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

    ConsolePageTransitionState _pageTransition{ ConsolePageTransitionState::IDLE };
    float _pageProgress{ 0.0f };
    float _pageScrollOffset{ 0.0f };

    std::vector<char> _consoleString{};
    std::vector<std::string> _consoleBacklog{};

private:
    // Worst-case label quad budget covers the prompt, five backlog lines and
    // the page labels built every frame.
    static constexpr int kOutputQuadsCount{ 128 * 6 };
    static constexpr float kPageHeight{ 96.0f };
    static constexpr float kPageTransitionDuration{ 0.25f };

    // Typed input character cap so the ":] " prompt plus the input stays
    // within the label fixed quad limit.
    static constexpr size_t kConsoleInputMaxChars{ 62 };

    // Stored console backlog lines, the oldest one is dropped when over cap.
    static constexpr size_t kConsoleBacklogMaxLines{ 8 };
};

}  // namespace tire
