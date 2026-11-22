module;

export module client : input;

import : keys;

namespace tire {

enum class InputTarget {
    //
    GAME,
    CONSOLE
};

// ============================================================================
// =================== Input ==================================================
// ============================================================================

export struct Input {
    Input() = default;

    Input( const Input& other ) = delete;
    Input( Input&& other ) = delete;

    auto operator=( const Input& other ) -> Input& = delete;
    auto operator=( Input&& other ) -> Input& = delete;

    virtual ~Input() = default;

    virtual auto eventWithKeycode( KeyCode key, bool down, int keycode ) -> void = 0;
    virtual auto mouseMotion( int dx, int dy ) -> void = 0;
};

}  // namespace tire
