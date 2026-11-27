module;

#include <memory>

export module client : render;

import graph;

namespace tire {

// ============================================================================
// =================== Render =================================================
// ============================================================================

export struct Render {
    Render() = default;

    Render( const Render& other ) = delete;
    Render( Render&& other ) = delete;

    auto operator=( const Render& other ) -> Render& = delete;
    auto operator=( Render&& other ) -> Render& = delete;

    virtual ~Render() = default;

    virtual auto preLoop() -> void = 0;
    virtual auto updateScreen() -> void = 0;
    virtual auto postLoop() -> void = 0;

    virtual auto attachScene( std::shared_ptr<Scene> scene ) -> void = 0;
};

}  // namespace tire
