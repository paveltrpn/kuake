module;

#include <cstddef>
#include <format>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

export module level : levelserver;

import common;
import gamelib;
import protocol;
import models;
import progdat;

import : level;

namespace tire {

// ============================================================================
// ============== LevelServer =================================================
// ============================================================================

export struct LevelServer final : Level {
    LevelServer() = delete;

    LevelServer( std::shared_ptr<tire::Storage> paks )
        : Level{ std::move( paks ) } {
        //
    }

    LevelServer( const LevelServer& other ) = delete;
    LevelServer( LevelServer&& other ) = delete;
    auto operator=( const LevelServer& other ) -> LevelServer& = delete;
    auto operator=( LevelServer&& other ) -> LevelServer& = delete;

    ~LevelServer() = default;

    // Loads the map shared with the client and processes it into the
    // collision world.
    auto loadLevel( std::string_view levelName ) -> void override {
        //
        try {
            loadMapBsp( levelName );
        } catch ( const exception::bad_value& e ) {
            throw exception::fatal( std::format( "still no recover if bsp lump not found. what -  \"{}\"", e.what() ) );
        }

        auto progsBytes = _paks->getLump( "progs.dat" );
        exception::assert( progsBytes.has_value(), [] { return std::format( "progs.dat not found in loaded paks" ); } );

        auto progData = std::make_shared<ProgData>( std::move( progsBytes.value() ) );

        _planes = _bsp->planes();
        _clipNodes = _bsp->clipNodes();
        _nodes = _bsp->nodes();
        _leaves = _bsp->leaves();
        _visibility = _bsp->visibility();
        _models = _bsp->models();

        const auto entities = _bsp->entities();

        _game = std::make_unique<GameLib>( std::move( progData ) );

        const auto worldVisibility = WorldVisibilitySct{
            ._planes = std::span<const BspPlane>{ _planes.data(), _planes.size() },
            ._nodes = std::span<const BspNodeShort>{ _nodes.data(), _nodes.size() },
            ._leaves = std::span<const BspLeafShort>{ _leaves.data(), _leaves.size() },
            ._visibility = std::span<const std::byte>{ _visibility.data(), _visibility.size() },
        };

        const auto result = _game->initialize( levelName, worldHull(), worldVisibility, _models, entities );
        exception::assert( ( result == ResultCodesEnum::QCVM_OK ), [result] {
            return std::format( "QC world initialization failed: {}", resultString( result ) );
        } );
    }

    // Drops the collision world and the parsed bsp map data.
    auto releaseLevel() -> void override {
        //
        _game.reset();

        _planes.clear();
        _clipNodes.clear();
        _nodes.clear();
        _leaves.clear();
        _visibility.clear();
        _models.clear();

        _bsp.reset();
    }

    // Player collision hull built over the loaded world, the world outlives
    // every hull use because it is owned here.
    [[nodiscard]]
    auto worldHull() const -> HullSct {
        if ( !isLevelActive() ) {
            throw std::runtime_error( "worldHull requested with no level loaded" );
        }

        return HullSct{
            ._firstClipNode = _models.front()._headnode[1],
            ._clipNodes = std::span<const BspClipNodeShort>{ _clipNodes.data(), _clipNodes.size() },
            ._planes = std::span<const BspPlane>{ _planes.data(), _planes.size() },
            ._clipMins = { -16.0f, -16.0f, -24.0f },
            ._clipMaxs = { 16.0f, 16.0f, 32.0f },
        };
    }

    auto spawnPlayer() -> ResultCodesEnum {
        if ( !_game ) {
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        return _game->spawnPlayer();
    }

    auto submitUserCmd( const sproto::UserCmdSct& cmd ) -> void {
        if ( _game ) {
            _game->submitUserCmd( cmd );
        }
    }

    auto runFrame( float dt ) -> ResultCodesEnum {
        if ( !_game ) {
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        return _game->runFrame( dt );
    }

    [[nodiscard]]
    auto playerState() const -> PlayerStateSct {
        if ( !_game ) {
            return PlayerStateSct{};
        }
        return _game->playerState();
    }

    [[nodiscard]]
    auto staticEntities() const -> std::span<const sproto::StaticEntitySct> {
        if ( !_game ) {
            return {};
        }
        return _game->staticEntities();
    }

    [[nodiscard]]
    auto modelPrecaches() const -> std::span<const std::string> {
        if ( !_game ) {
            return {};
        }
        return _game->modelPrecaches();
    }

    [[nodiscard]]
    auto entityBaselines() const -> std::span<const sproto::EntityStateSct> {
        if ( !_game ) {
            return {};
        }
        return _game->entityBaselines();
    }

    [[nodiscard]]
    auto currentEntityStates() const -> std::vector<sproto::EntityStateSct> {
        if ( !_game ) {
            return {};
        }
        return _game->currentEntityStates();
    }

    auto completeInitialSnapshot() -> void {
        if ( _game ) {
            _game->completeInitialSnapshot();
        }
    }

private:
    // Collision world cut of the loaded map.
    std::vector<BspPlane> _planes{};
    std::vector<BspClipNodeShort> _clipNodes{};
    std::vector<BspNodeShort> _nodes{};
    std::vector<BspLeafShort> _leaves{};
    std::vector<std::byte> _visibility{};
    std::vector<BspModel> _models{};

    std::unique_ptr<GameLib> _game{};
};

}  // namespace tire
