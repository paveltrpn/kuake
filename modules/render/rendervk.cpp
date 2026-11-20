module;

#include <memory>

export module render : render;

import engcontrol;
import graph;
import log;
import ui;

import : timer;

namespace tire {

// ============================================================================
// =================== Render =================================================
// ============================================================================

export struct Render final {
    explicit Render() {
        try {
            _ui = std::make_shared<UiVK>();
        } catch ( const std::runtime_error& e ) {
            log::fatal()( "Exception thrown while creating render:\n{}", e.what() );
        }
    }

    Render( const Render& other ) = delete;
    Render( Render&& other ) = delete;

    auto operator=( const Render& other ) -> Render& = delete;
    auto operator=( Render&& other ) -> Render& = delete;

    ~Render() = default;

    [[nodiscard]]
    auto isRun() -> bool;

    auto preLoop() -> void;
    auto frame() -> void;
    auto postLoop() -> void;

    auto attachScene( std::shared_ptr<Scene> scene ) -> void {
        if ( _scene.get() ) {
            log::fatal()( "Can not attach scene twice!" );
        }

        _scene = std::move( scene );
    }

private:
    uint32_t _currentFrame{ 0 };

    // Scene.
    std::shared_ptr<Scene> _scene{};

    // Ui.
    std::shared_ptr<UiVK> _ui{};

    Timer _timer{};
};

}  // namespace tire
