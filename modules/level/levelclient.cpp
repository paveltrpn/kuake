module;

#include <cstddef>
#include <cstdio>
#include <format>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

#include <vulkan/vulkan.h>

export module level : levelclient;

import gamelib;
import common;
import program;
import pipeline;
import fileres;
import bsp;
import models;
import graph;
import context;
import log;
import algebra;

import : level;

namespace tire {

// Quake units to scene units scale, mirrors updatescreen.cpp.
constexpr auto d_worldScale = float{ 1.0f / 64.0f };

auto loadPalette( const std::shared_ptr<tire::PakCollection>& paks ) -> std::shared_ptr<Palette> {
    auto data = paks->getLump( d_paletteLumpPath );

    if ( !data.has_value() ) {
        throw std::runtime_error( std::format( "pak: palette entry {} not found in loaded paks", d_paletteLumpPath ) );
    }

    return std::make_shared<Palette>( std::move( *data ) );
}

// ============================================================================
// ============== LevelClient =================================================
// ============================================================================

export struct LevelClient final : Level {
    LevelClient() = delete;

    LevelClient( std::shared_ptr<tire::PakCollection> paks )
        : Level{ std::move( paks ) }
        , _levelGraph{ std::make_shared<Locale>() } {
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

        _game = std::make_unique<GameLibClient>();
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

        try {
            loadMapBsp( levelName );
        } catch ( const exception::bad_value& e ) {
            log::error( "load map exception:\n{}", e.what() );

            // TODO: We can handle this, right?
            throw exception::fatal{ "terminate" };
        }

        try {
            buildLevelGraph();
        } catch ( const exception::bad_value& e ) {
            // And this we can not handle.
            log::error( "can't build level graph, message:\n{}", e.what() );

            throw exception::fatal{ "terminate" };
        }
    }

    // Drop the level graph and the parsed bsp map data.
    auto releaseLevel() -> void override {
        //
        _levelGraph.reset();
        _level.reset();
    }

    // Get camera object, driven by the client snapshots. Consumed by the
    // client to apply server state and to feed the console camera data.
    [[nodiscard]]
    auto camera() const -> std::shared_ptr<View> {
        //
        return _camera;
    }

    auto traverse( const VkCommandBuffer cb, float dt ) -> void {
        const auto [width, height] = Context::instance().currentExtent();

        if ( height > 0 ) {
            _camera->setAspect( static_cast<float>( width ) / static_cast<float>( height ) );
        }

        _camera->traverse( dt );

        if ( !_levelGraph ) {
            return;
        }

        auto lightVisitor = LightCollectorVisitor{};
        _levelGraph->accept( lightVisitor );

        auto brushVisitor = BrushDrawVisitor{ cb, _camera->projectionMatrix(), _camera->viewMatrix() };
        _levelGraph->accept( brushVisitor );

        auto mdlVisitor =
            MdlDrawVisitor{ cb, dt, _camera->projectionMatrix(), _camera->viewMatrix(), lightVisitor.omniLights() };
        _levelGraph->accept( mdlVisitor );
    }

private:
    auto buildLevelGraph() -> void {
        //
        // Quake palette from the loaded paks.

        const auto palette = loadPalette( _paks );

        const auto setLayout = _pipelineBsp->descSetsLayout()[0];

        // Attach BSP models nodes.
        {
            auto bspSg = std::make_shared<StateGroup>( _pipelineBsp );

            auto resources = std::make_shared<BrushRenderResources>( _level.get(), palette, setLayout );

            const auto models = _level->models();

            for ( const auto& model : models ) {
                auto drawable = std::make_shared<BrushDrawable>( resources, _level->faceGeometry( model ) );

                auto tg = std::make_shared<TransformGroup>();
                tg->attach( drawable );
                tg->setMatrix( algebra::translate( 0.0f, 0.0f, 0.0f ) *
                               algebra::scale( d_worldScale, d_worldScale, d_worldScale ) );

                bspSg->attach( tg );
            }

            _levelGraph->attachStateGroup( bspSg );
        }

        // Attach MDL models nodes.
        {
            const auto skinLayout = _pipelineMdl->descSetsLayout()[0];

            auto mdlSg = std::make_shared<StateGroup>( _pipelineMdl );

            for ( const auto& entity : _level->entities() ) {
                const auto classname = entity.getValue( "classname" );

                if ( !classname.has_value() ) {
                    continue;
                }

                auto entry = std::string{};

                if ( classname.value() == "monster_army" ) {
                    entry = "progs/soldier.mdl";
                }

                if ( classname.value() == "monster_dog" ) {
                    entry = "progs/dog.mdl";
                }

                if ( entry.empty() ) {
                    continue;
                }

                const auto originText = entity.getValue( "origin" );

                if ( !originText.has_value() ) {
                    log::warning( "mdl: {} is missing its origin", classname.value() );
                    continue;
                }

                auto origin = algebra::vector3f{};

                if ( std::sscanf( originText.value().c_str(), "%f %f %f", &origin[0], &origin[1], &origin[2] ) != 3 ) {
                    log::warning( "mdl: {} has a malformed origin", classname.value() );
                    continue;
                }

                auto data = _paks->getLump( entry );

                if ( !data.has_value() ) {
                    throw std::runtime_error( std::format( "mdl: entry {} not found in loaded paks", entry ) );
                }

                auto mdl = std::make_shared<Mdl>( std::move( *data ) );

                auto drawable = std::make_shared<MdlDrawable>( mdl, palette, skinLayout );

                auto tg = std::make_shared<TransformGroup>();
                tg->attach( drawable );
                tg->setMatrix( algebra::translate( origin.x() * d_worldScale, origin.y() * d_worldScale,
                                                   origin.z() * d_worldScale ) *
                               algebra::scale( d_worldScale, d_worldScale, d_worldScale ) );

                mdlSg->attach( tg );
            }

            _levelGraph->attachStateGroup( mdlSg );
        }
    }

private:
    // Render data.
    std::shared_ptr<tire::PipelineMdl> _pipelineMdl{};
    std::shared_ptr<tire::PipelineBsp> _pipelineBsp{};

    // Camera driven by the client snapshots.
    std::shared_ptr<View> _camera{ std::make_shared<View>() };

    // Graph.
    std::shared_ptr<Locale> _levelGraph{};
};

}  // namespace tire
