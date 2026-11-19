module;

#include <memory>

export module render : render;

import engcontrol;
import graph;
import log;

import : timer;
import : uivk;
import : testbox;

namespace tire {

// ============================================================================
// =================== Render =================================================
// ============================================================================

export struct Render final {
    explicit Render();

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

    auto attachScene( std::shared_ptr<Scene> scene ) -> void;

    [[nodiscard]]
    auto holdMouse() const -> bool;

private:
    bool _run{};

    uint32_t _currentFrame{ 0 };

    // Scene.
    std::shared_ptr<Scene> _scene{};

    // Ui.
    std::shared_ptr<UiVK> _ui{};

    // Test box.
    std::shared_ptr<TestBox> _testBox{};

    Timer _timer{};
};

Render::Render() {
    try {
        _ui = std::make_shared<UiVK>();

        _testBox = std::make_shared<TestBox>();
        _testBox->setPosition( 0.0f, 0.0f, -2.5f );

        _run = true;
    } catch ( const std::runtime_error& e ) {
        log::fatal()( "Exception thrown while creating render:\n{}", e.what() );
    }
}

auto Render::isRun() -> bool {
    //
    return _run;
}

auto Render::attachScene( std::shared_ptr<Scene> scene ) -> void {
    if ( _scene.get() ) {
        log::fatal()( "Can not attach scene twice!" );
    }

    _scene = std::move( scene );
}

}  // namespace tire
