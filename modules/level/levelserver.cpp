module;

#include <memory>
#include <span>

export module level : levelserver;

import : level;

namespace tire {

export struct LevelServer final : Level {
    LevelServer() = delete;

    LevelServer( std::span<std::shared_ptr<Pak>> paks )
        : Level{ paks } {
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

private:
};

}  // namespace tire
