module;

#include <format>
#include <memory>
#include <optional>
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
        auto progsBytes = _paks->getLump( "progs.dat" );
        if ( !progsBytes.has_value() ) {
            throw exception::fatal{ "progs.dat not found in loaded paks" };
        }

        try {
            _progData = std::make_shared<ProgData>( std::move( progsBytes.value() ) );
        } catch ( const exception::bad_value& e ) {
            throw exception::fatal{ std::format( "bad value exception caught, message:\n{}", e.what() ) };
        }

        _game = std::make_unique<GameLib>();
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
        loadMapBsp( levelName );

        _planes = _level->planes();
        _clipNodes = _level->clipNodes();
        _models = _level->models();

        const auto spawnEntity = _level->classnameGet( "info_player_start" );

        if ( !spawnEntity.has_value() ) {
            throw std::runtime_error( std::format( "levelserver: no info_player_start found in {}", levelName ) );
        }

        _game = std::make_unique<GameLib>();
        const auto result = _game->initialize( _progData, levelName, worldHull(), *spawnEntity );
        if ( result != ResultCodesEnum::QCVM_OK ) {
            throw std::runtime_error(
                std::format( "levelserver: QC world initialization failed: {}", resultString( result ) ) );
        }
    }

    // Drops the collision world and the parsed bsp map data.
    auto releaseLevel() -> void override {
        //
        _game.reset();

        _planes = std::vector<BspPlane>{};
        _clipNodes = std::vector<BspClipNodeShort>{};
        _models = std::vector<BspModel>{};
        _level.reset();
    }

    // Player collision hull built over the loaded world, the world outlives
    // every hull use because it is owned here.
    [[nodiscard]]
    auto worldHull() const -> HullSct {
        if ( !isLevelActive() ) {
            throw std::runtime_error( "levelserver: worldHull requested with no level loaded" );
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

    auto completeInitialSnapshot() -> void {
        if ( _game ) {
            _game->completeInitialSnapshot();
        }
    }

private:
    // Collision world cut of the loaded map.
    std::vector<BspPlane> _planes{};
    std::vector<BspClipNodeShort> _clipNodes{};
    std::vector<BspModel> _models{};

    std::unique_ptr<GameLib> _game{};
    std::shared_ptr<ProgData> _progData{};
};

}  // namespace tire
