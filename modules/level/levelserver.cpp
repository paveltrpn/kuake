module;

#include <memory>
#include <vector>

export module level : levelserver;

import : level;

namespace tire {

export struct LevelServer final : Level {
    LevelServer() = delete;

    LevelServer( std::vector<std::unique_ptr<Pak>> paks )
        : Level{ std::move( paks ) } {
        //
    }

    LevelServer( const LevelServer& other ) = delete;
    LevelServer( LevelServer&& other ) = delete;
    auto operator=( const LevelServer& other ) -> LevelServer& = delete;
    auto operator=( LevelServer&& other ) -> LevelServer& = delete;

    ~LevelServer() = default;

    auto loadLevel( std::string_view levelName ) -> void override {
        //
    }

    auto releaseLevel() -> void override {
        //
    }

private:
};

}  // namespace tire
