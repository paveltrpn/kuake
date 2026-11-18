module;

#include <memory>

export module render : rendervk;

import engcontrol;
import graph;
import log;
import : timer;
import : uivk;
import : testbox;

namespace tire {

// ============================================================================
// =================== RenderVK ===============================================
// ============================================================================

export struct RenderVK final {
    explicit RenderVK();

    RenderVK( const RenderVK& other ) = delete;
    RenderVK( RenderVK&& other ) = delete;

    auto operator=( const RenderVK& other ) -> RenderVK& = delete;
    auto operator=( RenderVK&& other ) -> RenderVK& = delete;

    ~RenderVK() = default;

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

    bool _holdMouse{ false };

    float _mouseSensitivity{ 0.005f };
};

RenderVK::RenderVK()
    : _mouseSensitivity{ EngControl::cvar()->value( "sensitivity" ) } {
    try {
        _ui = std::make_shared<UiVK>();

        _testBox = std::make_shared<TestBox>();
        _testBox->setPosition( 0.0f, 0.0f, -2.5f );

        _run = true;
    } catch ( const std::runtime_error& e ) {
        log::fatal()( "Exception thrown while creating render:\n{}", e.what() );
    }
}

auto RenderVK::isRun() -> bool {
    //
    return _run;
}

auto RenderVK::attachScene( std::shared_ptr<Scene> scene ) -> void {
    if ( _scene.get() ) {
        log::fatal()( "Can not attach scene twice!" );
    }

    _scene = std::move( scene );
}

auto RenderVK::holdMouse() const -> bool {
    //
    return _holdMouse;
}

}  // namespace tire
