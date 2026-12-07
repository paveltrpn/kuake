module;

#include <array>
#include <cstddef>
#include <cstring>
#include <format>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include <vulkan/vulkan.h>

export module level : levelclient;

import program;
import pipeline;
import pak;
import bsp;
import mdl;
import graph;
import context;
import log;
import algebra;

import : level;

namespace tire {

// Quake units to scene units scale, mirrors updatescreen.cpp.
constexpr auto d_worldScale = float{ 1.0f / 64.0f };

// Test model row anchor in scene units, placed alongside the player spawn
// spot: the server spawn origin (544, 288, 33) qu maps to (8.5, 4.5, 0.52)
// with the 1/64 world scale, the spawn look direction is +Y and the row
// floats ~3 units ahead of the spawn eye.
constexpr auto d_testRowAnchor = std::array<float, 3>{ 8.5f, 7.5f, 0.52f };

// Loads the Quake palette lump from the loaded paks by name and validates
// its fixed size.
auto loadPalette( const std::shared_ptr<tire::PakCollection>& paks ) -> std::array<std::byte, d_paletteLumpSize> {
    const auto data = paks->getLump( d_paletteLumpPath );

    if ( !data.has_value() ) {
        throw std::runtime_error(
            std::format( "pak: palette entry {} not found in loaded paks", d_paletteLumpPath ) );
    }

    if ( data->size() != d_paletteLumpSize ) {
        throw std::runtime_error( std::format( "pak: palette entry {} has size {} bytes, expected {}",
                                               d_paletteLumpPath, data->size(), d_paletteLumpSize ) );
    }

    auto palette = std::array<std::byte, d_paletteLumpSize>{};

    std::memcpy( palette.data(), data->data(), palette.size() );

    return palette;
}

// ============================================================================
// ============== LevelClient =================================================
// ============================================================================

export struct LevelClient final : Level {
    LevelClient() = delete;

    LevelClient( std::shared_ptr<tire::PakCollection> paks )
        : Level{ std::move( paks ) } {
        //
        {
            auto program = tire::Program{ tire::TextProgramSource( "mdl" ) };
            _pipelineMdl = std::make_shared<tire::PipelineMdl>();
            _pipelineMdl->buildPipeline( program );
        }

        {
            auto program = tire::Program{ tire::TextProgramSource( "bsp" ) };
            _pipelineBsp = std::make_shared<tire::PipelineBsp>();
            _pipelineBsp->buildPipeline( program );
        }
    }

    LevelClient( const LevelClient& other ) = delete;
    LevelClient( LevelClient&& other ) = delete;
    auto operator=( const LevelClient& other ) -> LevelClient& = delete;
    auto operator=( LevelClient&& other ) -> LevelClient& = delete;

    ~LevelClient() = default;

    // Accept map name and search appropriate map across pak files, load it
    // and build the level graph for the client render passes.
    auto loadLevel( std::string_view levelName ) -> void override {
        //
        auto data = _paks->getLump( levelName );

        if ( !data.has_value() ) {
            throw std::runtime_error( std::format( "levelclient: entry {} not found in loaded paks", levelName ) );
        }

        buildLevelGraph( std::move( *data ) );
    }

    // Drop the level graph and the parsed bsp map data.
    auto releaseLevel() -> void override {
        //
        _levelGraph.reset();
        _level.reset();
    }

    // Get current level graph root to traverse it. Consumed by render.
    [[nodiscard]]
    auto levelGraph() const -> std::shared_ptr<Locale> {
        //
        return _levelGraph;
    }

    // Get camera object, driven by the client snapshots. Consumed by the
    // client to apply server state and to feed the console camera data.
    [[nodiscard]]
    auto camera() const -> std::shared_ptr<FlyCamera> {
        //
        return _camera;
    }

    // Per-frame walk of the level graph: collect the omni lights first,
    // then draw every mdl drawable with the lights bound. Mirrors the
    // removed Scene::walk for the single level locale.
    auto walk( const VkCommandBuffer cb, float dt ) -> void {
        const auto [width, height] = Context::instance().currentExtent();

        if ( height > 0 ) {
            _camera->setAspect( static_cast<float>( width ) / static_cast<float>( height ) );
        }

        _camera->traverse( dt );

        if ( !_levelGraph ) {
            return;
        }

        // kogl Scene parity: collect the omni lights per frame before drawing.
        auto collector = LightCollectorVisitor{};

        _levelGraph->accept( collector );

        auto dv = MdlDrawVisitor{ cb, dt, _camera->projectionMatrix(), _camera->viewMatrix(), collector.omniLights() };

        _levelGraph->accept( dv );
    }

    // Attaches the mdl test models into the level locale: the fixed test
    // entries loaded from the paks laid out in one row along +X with gaps,
    // each normalized to ~unit scale, all anchored alongside the player
    // spawn spot, all animated by the mdl draw pass. Parity with the
    // removed test scene: fully artificial, test only content.
    auto attachTestModels() -> void {
        if ( !_levelGraph ) {
            log::warning( "levelclient: no level graph built, mdl test models not attached" );

            return;
        }

        // Fixed test list for now: mdl entries pulled from the loaded paks.
        const auto mdlEntries = std::vector<std::string>{ "progs/wizard.mdl", "progs/soldier.mdl", "progs/knight.mdl" };

        // Quake palette from the loaded paks.
        const auto palette = loadPalette( _paks );

        const auto skinLayout = _pipelineMdl->pipelineSescSetsLayout()[0];

        auto sg = std::make_shared<StateGroup>( _pipelineMdl );

        constexpr float gap{ 0.25f };

        float xCursor{};

        std::vector<float> positions{};
        std::vector<float> scales{};
        std::vector<std::shared_ptr<TransformGroup>> groups{};

        for ( const auto& entry : mdlEntries ) {
            auto data = _paks->getLump( entry );

            if ( !data.has_value() ) {
                throw std::runtime_error( std::format( "mdl: entry {} not found in loaded paks", entry ) );
            }

            auto mdl = std::make_shared<Mdl>( std::move( *data ) );

            auto drawable = std::make_shared<MdlDrawable>( mdl, palette, skinLayout );

            const auto radius = mdl->header()._boundingRadius;

            // Normalize to ~unit size so the row matches the server world
            // scale: the default camera starts at the spawn eye (0, -0.08,
            // 0.34) with azimuth 90 and elevation 0, looking along the row.
            auto scale = 1.0f;

            if ( radius > 0.0f ) {
                scale = 1.0f / radius;
            }

            auto tg = std::make_shared<TransformGroup>();
            tg->attach( drawable );

            positions.push_back( xCursor );
            xCursor += 1.0f * radius * scale + gap;

            scales.push_back( scale );
            groups.push_back( std::move( tg ) );

            log::info( "mdl: loaded {}, bounding radius {}", entry, radius );
        }

        // Center the row on the test anchor: alongside the player spawn
        // spot, models float at the spawn origin height.
        const auto anchor = algebra::vector3f{ d_testRowAnchor };

        const auto shift = -( positions.front() + positions.back() ) * 0.5f;

        for ( size_t i{ 0 }; i < groups.size(); ++i ) {
            const auto x = anchor.x() + positions[i] + shift;

            groups[i]->setMatrix( algebra::translate( x, anchor.y(), anchor.z() ) *
                                  algebra::scale( scales[i], scales[i], scales[i] ) );

            sg->attach( groups[i] );
        }

        // Omni lights above and around the model row so the per-pixel forward
        // lighting in the mdl shaders has something to work with.
        const auto lights = std::vector<std::tuple<algebra::vector3f, algebra::vector3f, float, float>>{
            { algebra::vector3f{ -1.5f, 2.0f, 1.0f }, algebra::vector3f{ 1.0f, 1.0f, 1.0f }, 3.0f, 16.0f },
            { algebra::vector3f{ 3.0f, 2.0f, 0.0f }, algebra::vector3f{ 1.0f, 1.0f, 1.0f }, 3.0f, 16.0f },
            { algebra::vector3f{ 0.0f, 1.0f, 2.5f }, algebra::vector3f{ 1.0f, 1.0f, 1.0f }, 3.0f, 16.0f },
        };

        for ( auto [offset, color, intensity, radius] : lights ) {
            auto light = std::make_shared<OmniLight>();
            light->setColor( color );
            light->setIntensity( intensity );
            light->setRadius( radius );

            auto lightPos = anchor + offset;

            auto tg = std::make_shared<TransformGroup>();
            tg->setMatrix( algebra::translate( lightPos ) );

            tg->attach( light );
            sg->attach( tg );
        }

        _levelGraph->attachStateGroup( sg );
    }

private:
    // Build a level graph to render for. Level graph is a root locale with attached
    // state groups and child geometry (drawable) nodes - such as mdl`s, bsp
    // geometry and other.
    auto buildLevelGraph( std::vector<std::byte> bspData ) -> void {
        //
        _level = std::make_unique<Bsp>( std::move( bspData ) );

        // Non-owning aliasing pointer into the base level storage:
        // BspDrawable and BspBuffer copy all needed data during construction
        // and never retain the pointer, so the alias is only valid within
        // this scope.
        auto bsp = std::shared_ptr<Bsp>{ std::shared_ptr<Bsp>{}, _level.get() };

        // Quake palette from the loaded paks.
        const auto palette = loadPalette( _paks );

        const auto setLayout = _pipelineBsp->pipelineSescSetsLayout()[0];

        auto sg = std::make_shared<StateGroup>( _pipelineBsp );

        // Single base texture MVP: pick the first miptex with pixel data.
        const auto textures = bsp->textures();

        auto miptexIndex = size_t{};

        while ( ( miptexIndex < textures.size() ) && textures[miptexIndex]._pixels.empty() ) {
            ++miptexIndex;
        }

        if ( miptexIndex >= textures.size() ) {
            throw std::runtime_error( "bsp: no textured miptex found in loaded level" );
        }

        // Texture names on disk are not guaranteed to be NUL terminated, bound
        // the name to the first NUL or the full 16 bytes for the log line.
        size_t nameLength{ 0 };
        while ( ( nameLength < textures[miptexIndex]._name.size() ) &&
                ( textures[miptexIndex]._name[nameLength] != '\0' ) ) {
            ++nameLength;
        }

        const auto textureName = std::string_view{ textures[miptexIndex]._name.data(), nameLength };

        log::info( "bsp: base texture index {} \"{}\"", miptexIndex, textureName );

        auto drawable = std::make_shared<BspDrawable>( bsp, miptexIndex, palette, setLayout );

        auto tg = std::make_shared<TransformGroup>();
        tg->attach( drawable );
        tg->setMatrix( algebra::translate( 0.0f, 0.0f, 0.0f ) *
                       algebra::scale( d_worldScale, d_worldScale, d_worldScale ) );

        sg->attach( tg );

        auto locale = std::make_shared<Locale>();
        locale->attachStateGroup( sg );

        _levelGraph = locale;
    }

private:
    // Render data.
    std::shared_ptr<tire::PipelineMdl> _pipelineMdl{};
    std::shared_ptr<tire::PipelineBsp> _pipelineBsp{};

    // Camera driven by the client snapshots.
    std::shared_ptr<FlyCamera> _camera{ std::make_shared<FlyCamera>() };

    // Graph.
    std::shared_ptr<Locale> _levelGraph{};
};

}  // namespace tire
