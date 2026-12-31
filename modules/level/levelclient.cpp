module;

#include <charconv>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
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
        resetEntities();
        resetStatics();
        _mdlCache.clear();

        _brushDrawables.clear();

        _bspStateGroup.reset();
        _mdlStateGroup.reset();
        _palette.reset();
        _levelGraph.reset();
        _bsp.reset();

        _totalEntitiesCount = 0;
        _mdlEntitiesCount = 0;
        _bspEntitiesCount = 0;
        _spriteEntitiesCount = 0;
    }

    [[nodiscard]]
    auto camera() const -> std::shared_ptr<View> {
        //
        return _camera;
    }

    [[nodiscard]]
    auto totalEntitiesCount() const -> size_t {
        return _totalEntitiesCount;
    }

    [[nodiscard]]
    auto mdlEntitiesCount() const -> size_t {
        return _mdlEntitiesCount;
    }

    [[nodiscard]]
    auto bspEntitiesCount() const -> size_t {
        return _bspEntitiesCount;
    }

    [[nodiscard]]
    auto spriteEntitiesCount() const -> size_t {
        return _spriteEntitiesCount;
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

        auto drawable = createMdlDrawable( entity._model );
        if ( !drawable ) {
            return false;
        }

        drawable->setLogicalFrame( static_cast<size_t>( entity._frame ) );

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

    auto setModelPrecaches( std::span<const std::string> models ) -> bool {
        if ( !_mdlStateGroup || !_entityRecords.empty() ) {
            return false;
        }

        _modelPrecaches.assign( models.begin(), models.end() );
        return true;
    }

    auto setEntityBaseline( const sproto::EntityStateSct& baseline ) -> bool {
        if ( !validEntityState( baseline ) ) {
            return false;
        }

        auto& record = _entityRecords[baseline._entityNumber];
        record._baseline = baseline;
        return true;
    }

    auto updateEntities( std::span<const sproto::EntityStateSct> states ) -> bool {
        if ( !_mdlStateGroup || !_palette ) {
            return false;
        }

        auto present = std::unordered_set<uint32_t>{};
        present.reserve( states.size() );

        for ( const auto& state : states ) {
            if ( !validEntityState( state ) || !present.insert( state._entityNumber ).second ) {
                return false;
            }

            auto found = _entityRecords.find( state._entityNumber );
            auto createNode = found == _entityRecords.end();
            if ( found != _entityRecords.end() ) {
                if ( !found->second._entity && !found->second._drawable ) {
                    createNode = true;
                } else if ( !found->second._entity || !found->second._drawable ) {
                    return false;
                }
            }

            if ( createNode ) {
                auto drawable = createMdlDrawable( _modelPrecaches[state._modelIndex] );
                if ( !drawable ) {
                    return false;
                }

                auto entityNode = std::make_shared<Entity>();
                applyEntityState( entityNode, drawable, state );
                entityNode->attach( drawable );
                _mdlStateGroup->attach( entityNode );

                if ( found == _entityRecords.end() ) {
                    auto record = ClientEntityRecordSct{
                        ._baseline = state,
                        ._current = state,
                        ._entity = std::move( entityNode ),
                        ._drawable = std::move( drawable ),
                        ._modelIndex = state._modelIndex,
                    };
                    _entityRecords.emplace( state._entityNumber, std::move( record ) );
                } else {
                    found->second._current = state;
                    found->second._entity = std::move( entityNode );
                    found->second._drawable = std::move( drawable );
                    found->second._modelIndex = state._modelIndex;
                }

                continue;
            }

            auto& record = found->second;
            if ( record._modelIndex != state._modelIndex ) {
                auto drawable = createMdlDrawable( _modelPrecaches[state._modelIndex] );
                if ( !drawable ) {
                    return false;
                }

                drawable->setLogicalFrame( static_cast<size_t>( state._frame ) );
                record._entity->detach( record._drawable.get() );
                record._entity->attach( drawable );
                record._drawable = std::move( drawable );
            }

            applyEntityState( record._entity, record._drawable, state );
            record._current = state;
            record._modelIndex = state._modelIndex;
        }

        for ( auto it = _entityRecords.begin(); it != _entityRecords.end(); ) {
            if ( present.contains( it->first ) ) {
                ++it;
                continue;
            }

            if ( it->second._entity ) {
                _mdlStateGroup->detach( it->second._entity.get() );
            }
            it = _entityRecords.erase( it );
        }

        return true;
    }

    auto resetEntities() -> void {
        for ( const auto& entry : _entityRecords ) {
            if ( _mdlStateGroup && entry.second._entity ) {
                _mdlStateGroup->detach( entry.second._entity.get() );
            }
        }

        _entityRecords.clear();
        _modelPrecaches.clear();
    }

    auto traverse( const VkCommandBuffer cb, float dt ) -> void {
        const auto [width, height] = Context::instance().currentExtent();

        if ( height > 0 ) {
            _camera->setAspect( static_cast<float>( width ) / static_cast<float>( height ) );
        }

        _camera->traverse( dt );

        if ( !_levelGraph ) {
            _totalEntitiesCount = 0;
            _mdlEntitiesCount = 0;
            _bspEntitiesCount = 0;
        _spriteEntitiesCount = 0;
            return;
        }

        auto processEntityVisitor = ProcessEntityVisitor{};
        _levelGraph->accept( processEntityVisitor );

        _totalEntitiesCount = processEntityVisitor.totalEntitiesCount();
        _mdlEntitiesCount = processEntityVisitor.mdlEntitiesCount();
        _bspEntitiesCount = processEntityVisitor.bspEntitiesCount();
        _spriteEntitiesCount = processEntityVisitor.spriteEntitiesCount();

        auto lightVisitor = LightCollectorVisitor{};
        _levelGraph->accept( lightVisitor );

        auto brushVisitor = BrushDrawVisitor{ cb, _camera->projectionMatrix(), _camera->viewMatrix() };
        _levelGraph->accept( brushVisitor );

        auto mdlVisitor =
            MdlDrawVisitor{ cb, dt, _camera->projectionMatrix(), _camera->viewMatrix(), lightVisitor.omniLights() };
        _levelGraph->accept( mdlVisitor );
    }

private:
    struct ClientEntityRecordSct {
        sproto::EntityStateSct _baseline{};
        sproto::EntityStateSct _current{};
        std::shared_ptr<Entity> _entity{};
        std::shared_ptr<MdlDrawable> _drawable{};
        uint32_t _modelIndex{};
    };

    [[nodiscard]]
    auto validEntityState( const sproto::EntityStateSct& state ) const -> bool {
        if ( state._entityNumber < 2 || state._modelIndex >= _modelPrecaches.size() ) {
            return false;
        }

        const auto& model = _modelPrecaches[state._modelIndex];
        if ( model.size() <= 4 || !model.ends_with( ".mdl" ) ) {
            return false;
        }

        for ( size_t i{}; i < state._origin.size(); ++i ) {
            if ( !std::isfinite( state._origin[i] ) || !std::isfinite( state._angles[i] ) ) {
                return false;
            }
        }

        return true;
    }

    [[nodiscard]]
    auto createMdlDrawable( const std::string& model ) -> std::shared_ptr<MdlDrawable> {
        // log::debug( "request create mdl drawable \"{}\"", model );

        auto mdl = std::shared_ptr<Mdl>{};

        // Search in cache first...
        const auto cached = _mdlCache.find( model );
        if ( cached != _mdlCache.end() ) {
            // ...found...
            mdl = cached->second;
        } else {
            //...or load from pack lump...
            auto data = _paks->getLump( model );
            if ( !data.has_value() ) {
                log::error( "MDL {} not found in loaded paks", model );
                return {};
            }

            try {
                mdl = std::make_shared<Mdl>( std::move( *data ), _palette, _pipelineMdl->descSetsLayout()[0] );
            } catch ( const exception::bad_value& e ) {
                log::error( "can't create MDL drawable for {}:\n{}", model, e.what() );
                return {};
            }

            // ...and store loaded MDL data in cache.
            _mdlCache.emplace( model, mdl );
        }

        // Create a new entity drawable node.
        try {
            return std::make_shared<MdlDrawable>( mdl );
        } catch ( const exception::bad_value& e ) {
            log::error( "can't create MDL drawable for {}:\n{}", model, e.what() );
            return {};
        }
    }

    auto applyEntityState( const std::shared_ptr<Entity>& entityNode, const std::shared_ptr<MdlDrawable>& drawable,
                           const sproto::EntityStateSct& state ) -> void {
        auto entityData = entity_t{};
        for ( size_t i{}; i < state._origin.size(); ++i ) {
            entityData.origin[i] = state._origin[i];
            entityData.angles[i] = state._angles[i];
        }
        entityData.skinnum = state._skin;

        entityNode->setEntity( entityData );
        drawable->setLogicalFrame( static_cast<size_t>( state._frame ) );
    }

    [[nodiscard]]
    auto inlineModelIndex( std::string_view name ) const -> std::optional<int32_t> {
        // Model name must be something `*56` `*111` etc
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
            _mdlStateGroup = std::make_shared<StateGroup>( _pipelineMdl );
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

    size_t _totalEntitiesCount{};
    size_t _mdlEntitiesCount{};
    size_t _bspEntitiesCount{};
    size_t _spriteEntitiesCount{};

    std::shared_ptr<StateGroup> _bspStateGroup{};
    std::shared_ptr<StateGroup> _mdlStateGroup{};

    std::vector<std::shared_ptr<BrushDrawable>> _brushDrawables{};

    std::vector<std::shared_ptr<Entity>> _staticBspNodes{};
    std::vector<std::shared_ptr<Entity>> _staticMdlNodes{};

    std::unordered_map<std::string, std::shared_ptr<Mdl>> _mdlCache{};
    std::vector<std::string> _modelPrecaches{};
    std::unordered_map<uint32_t, ClientEntityRecordSct> _entityRecords{};
};

}  // namespace tire
