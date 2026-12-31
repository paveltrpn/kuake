module;

#include <charconv>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <vulkan/vulkan.h>

export module level : levelclient;

import common;
import program;
import pipeline;
import fileres;
import models;
import graph;
import context;
import log;
import algebra;
import protocol;

import : level;

namespace tire {

// Quake units to scene units scale, mirrors updatescreen.cpp.
constexpr auto d_worldScale = float{ 1.0f / 64.0f };

// ============================================================================
// ============== LevelClient =================================================
// ============================================================================

export struct LevelClient final : Level {
    LevelClient() = delete;

    LevelClient( std::shared_ptr<tire::Storage> paks )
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
        resetStatics();

        _brushDrawables.clear();

        _bspStateGroup.reset();
        _mdlStateGroup.reset();
        _palette.reset();
        _levelGraph.reset();
        _bsp.reset();
    }

    [[nodiscard]]
    auto camera() const -> std::shared_ptr<View> {
        //
        return _camera;
    }

    auto spawnStatic( const sproto::StaticEntitySct& entity ) -> bool {
        if ( !_bsp || !_bspStateGroup ) {
            return false;
        }

        const auto parsedIndex = inlineModelIndex( entity._model );
        if ( parsedIndex.has_value() ) {
            const auto modelIndex = static_cast<size_t>( parsedIndex.value() );
            if ( modelIndex >= _bsp->models().size() || modelIndex >= _brushDrawables.size() ) {
                return false;
            }

            const auto& drawable = _brushDrawables[modelIndex];
            if ( !drawable ) {
                return false;
            }

            auto entityNode = std::make_shared<Entity>();
            auto entityData = entity_t{};
            for ( size_t i{}; i < entity._origin.size(); ++i ) {
                entityData.origin[i] = entity._origin[i];
                entityData.angles[i] = entity._angles[i];
            }

            entityNode->setEntity( entityData );
            entityNode->attach( drawable );

            _bspStateGroup->attach( entityNode );
            _staticBspNodes.push_back( std::move( entityNode ) );

            return true;
        }

        if ( !entity._model.empty() && entity._model.front() == '*' ) {
            return false;
        }

        if ( entity._model.size() <= 4 || !entity._model.ends_with( ".mdl" ) || !_mdlStateGroup || !_palette ) {
            return false;
        }

        auto data = _paks->getLump( entity._model );
        if ( !data.has_value() ) {
            return false;
        }

        try {
            auto mdl = std::make_shared<Mdl>( std::move( *data ) );

            const auto skinLayout = _pipelineMdl->descSetsLayout()[0];
            auto drawable = std::make_shared<MdlDrawable>( mdl, _palette, skinLayout );

            auto entityNode = std::make_shared<Entity>();
            auto entityData = entity_t{};
            for ( size_t i{}; i < entity._origin.size(); ++i ) {
                entityData.origin[i] = entity._origin[i];
                entityData.angles[i] = entity._angles[i];
            }

            entityNode->setEntity( entityData );
            entityNode->attach( drawable );

            _mdlStateGroup->attach( entityNode );
            _staticMdlNodes.push_back( std::move( entityNode ) );

            return true;
        } catch ( const exception::bad_value& e ) {
            log::error( "can't create static MDL drawable for {}:\n{}", entity._model, e.what() );
            return false;
        }
    }

    auto resetStatics() -> void {
        for ( const auto& node : _staticBspNodes ) {
            if ( _bspStateGroup && node ) {
                _bspStateGroup->detach( node.get() );
            }
        }

        _staticBspNodes.clear();

        for ( const auto& node : _staticMdlNodes ) {
            if ( _mdlStateGroup && node ) {
                _mdlStateGroup->detach( node.get() );
            }
        }

        _staticMdlNodes.clear();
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

        auto processEntityVisitor = ProcessEntityVisitor{};
        _levelGraph->accept( processEntityVisitor );

        auto lightVisitor = LightCollectorVisitor{};
        _levelGraph->accept( lightVisitor );

        auto brushVisitor = BrushDrawVisitor{ cb, _camera->projectionMatrix(), _camera->viewMatrix() };
        _levelGraph->accept( brushVisitor );

        auto mdlVisitor =
            MdlDrawVisitor{ cb, dt, _camera->projectionMatrix(), _camera->viewMatrix(), lightVisitor.omniLights() };
        _levelGraph->accept( mdlVisitor );
    }

private:
    [[nodiscard]]
    auto inlineModelIndex( std::string_view name ) const -> std::optional<int32_t> {
        // MOdel name must be something `*56` `*111` etc
        if ( name.size() < 2 || name.front() != '*' ) {
            return std::nullopt;
        }

        const auto suffix = name.substr( 1 );
        for ( const auto digit : suffix ) {
            if ( std::isdigit( static_cast<unsigned char>( digit ) ) == 0 ) {
                return std::nullopt;
            }
        }

        auto index = int32_t{};
        const auto result = std::from_chars( suffix.data(), suffix.data() + suffix.size(), index );
        if ( result.ec != std::errc{} || result.ptr != suffix.data() + suffix.size() || index <= 0 ||
             index >= d_maxMapModels ) {
            return std::nullopt;
        }

        return index;
    }

    [[nodiscard]]
    auto staticTransform( const sproto::StaticEntitySct& entity ) const -> algebra::matrix4f {
        const auto [forward, right, up] = algebra::angleVectors( algebra::vector3f{ entity._angles } );

        auto rotation = algebra::matrix4f{};
        for ( size_t i{}; i < algebra::vector3f::size; ++i ) {
            rotation[i] = forward[i];
            rotation[4 + i] = -right[i];
            rotation[8 + i] = up[i];
        }

        return algebra::translate( entity._origin[0] * d_worldScale, entity._origin[1] * d_worldScale,
                                   entity._origin[2] * d_worldScale ) *
               rotation * algebra::scale( d_worldScale, d_worldScale, d_worldScale );
    }

    auto buildLevelGraph() -> void {
        //
        // Quake palette from the loaded paks.

        auto paletteData = _paks->getLump( d_paletteLumpPath );

        exception::assert( paletteData.has_value(), [] { return "palette not exist!"; } );

        _palette = std::make_shared<Palette>( std::move( *paletteData ) );

        const auto setLayout = _pipelineBsp->descSetsLayout()[0];

        // Attach BSP models nodes.
        {
            _bspStateGroup = std::make_shared<StateGroup>( _pipelineBsp );

            auto resources = std::make_shared<BrushRenderResources>( _bsp.get(), _palette, setLayout );

            const auto models = _bsp->models();
            _brushDrawables.clear();
            _brushDrawables.reserve( models.size() );

            for ( size_t modelIndex{}; modelIndex < models.size(); ++modelIndex ) {
                auto drawable = std::make_shared<BrushDrawable>( resources, _bsp->faceGeometry( models[modelIndex] ) );
                _brushDrawables.push_back( drawable );

                if ( modelIndex != 0 ) {
                    continue;
                }

                auto entityNode = std::make_shared<Entity>();
                entityNode->attach( drawable );

                _bspStateGroup->attach( entityNode );
            }

            _levelGraph->attachStateGroup( _bspStateGroup );
        }

        // Attach MDL models nodes.
        {
            const auto skinLayout = _pipelineMdl->descSetsLayout()[0];

            _mdlStateGroup = std::make_shared<StateGroup>( _pipelineMdl );

            for ( const auto& entity : _bsp->entities() ) {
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
                    log::warning( "{} is missing its origin", classname.value() );
                    continue;
                }

                auto origin = algebra::vector3f{};

                if ( std::sscanf( originText.value().c_str(), "%f %f %f", &origin[0], &origin[1], &origin[2] ) != 3 ) {
                    log::warning( "{} has a malformed origin", classname.value() );
                    continue;
                }

                auto data = _paks->getLump( entry );

                if ( !data.has_value() ) {
                    throw std::runtime_error( std::format( "entry {} not found in loaded paks", entry ) );
                }

                auto mdl = std::make_shared<Mdl>( std::move( *data ) );

                auto drawable = std::make_shared<MdlDrawable>( mdl, _palette, skinLayout );

                auto entityNode = std::make_shared<Entity>();

                entityNode->setEntity( entity_t{
                    .origin[0] = origin.x(),
                    .origin[1] = origin.y(),
                    .origin[2] = origin.z(),
                } );

                entityNode->attach( drawable );

                _mdlStateGroup->attach( entityNode );
            }

            _levelGraph->attachStateGroup( _mdlStateGroup );
        }
    }

private:
    // Render data.
    std::shared_ptr<tire::PipelineMdl> _pipelineMdl{};
    std::shared_ptr<tire::PipelineBsp> _pipelineBsp{};
    std::shared_ptr<Palette> _palette{};

    // Camera driven by the client snapshots.
    std::shared_ptr<View> _camera{ std::make_shared<View>() };

    // Graph.
    std::shared_ptr<Locale> _levelGraph{};

    std::shared_ptr<StateGroup> _bspStateGroup{};
    std::shared_ptr<StateGroup> _mdlStateGroup{};

    std::vector<std::shared_ptr<BrushDrawable>> _brushDrawables{};

    std::vector<std::shared_ptr<Entity>> _staticBspNodes{};
    std::vector<std::shared_ptr<Entity>> _staticMdlNodes{};
};

}  // namespace tire
