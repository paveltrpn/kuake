module;

#include <print>

export module client : input;

import console;

import : keys;

namespace tire {

// Tracked input destination for key events.
export enum class InputTarget {
    //
    GAME,
    CONSOLE,
    CHAT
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

    // Returns the currently tracked input target.
    [[nodiscard]]
    auto inputTarget() const -> InputTarget {
        //
        return _inputTarget;
    }

    // Flips the tracked input target between game input and console input.
    auto switchInputTarget( ConsolePagesList page ) -> void {
        switch ( page ) {
            case ConsolePagesList::CONSOLE: {
                _inputTarget = InputTarget::CONSOLE;
                return;
            }
            case ConsolePagesList::CHAT: {
                _inputTarget = InputTarget::CHAT;
                return;
            }
            default: {
                _inputTarget = InputTarget::GAME;
                return;
            }
        }
    }

public:
    InputTarget _inputTarget{ InputTarget::GAME };
};

}  // namespace tire
