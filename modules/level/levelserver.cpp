module;

#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

export module level : levelserver;

import : level;
import : hull;
import : collideworld;
import bsp;

namespace tire {

// ============================================================================
// ============== LevelServer =================================================
// ============================================================================

export struct LevelServer final : Level {
    LevelServer() = delete;

    LevelServer( std::shared_ptr<tire::PakCollection> paks )
        : Level{ std::move( paks ) } {
        //
    }

    LevelServer( const LevelServer& other ) = delete;
    LevelServer( LevelServer&& other ) = delete;
    auto operator=( const LevelServer& other ) -> LevelServer& = delete;
    auto operator=( LevelServer&& other ) -> LevelServer& = delete;

    ~LevelServer() = default;

    // Loads the map shared with the client and processes it into the
    // collision world: planes, clipnodes, models and the spawn spot.
    auto loadLevel( std::string_view levelName ) -> void override {
        //
        loadMapBsp( levelName );

        _world = CollideWorld{};
        _world._planes = _level->planes();
        _world._clipNodes = _level->clipNodes();
        _world._models = _level->models();
        _world._spawn = findSpawnPoint( _level->entities() );
    }

    // Drops the collision world and the parsed bsp map data.
    auto releaseLevel() -> void override {
        //
        _world = CollideWorld{};
        _level.reset();
    }

    // Map spawn spot, nullopt when the loaded map has no info_player_start.
    [[nodiscard]]
    auto spawnPoint() const -> std::optional<SpawnPointSct> {
        //
        return _world._spawn;
    }

    // Player collision hull built over the loaded world, the world outlives
    // every hull use because it is owned here.
    [[nodiscard]]
    auto worldHull() const -> HullSct {
        if ( !isLevelActive() ) {
            throw std::runtime_error( "levelserver: worldHull requested with no level loaded" );
        }

        return tire::worldHull( _world );
    }

private:
    // Collision world cut of the loaded map: planes, clipnodes, models and
    // the spawn point, owned here so the hull spans stay valid.
    CollideWorld _world{};
};

}  // namespace tire
