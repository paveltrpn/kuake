module;

#include <print>

export module client : input;

import console;
import common;
import protocol;

import : keys;

namespace tire {

constexpr auto d_inputEventCapacity = int{ 256 };
constexpr auto d_mouseSensitivity = float{ 0.022f };
constexpr auto d_maxPitch = float{ 80.0f };
constexpr auto d_minPitch = float{ -80.0f };

// Tracked input destination for key events.
export enum class InputTarget {
    //
    GAME,
    CONSOLE,
    CHAT
};

export enum class InputEventType : uint8_t {
    //
    KEY,
    MOUSE_MOTION
};

export struct InputEventSct {
    InputEventType _type{ InputEventType::KEY };
    KeyCode _key{ KeyCode{ 0 } };
    bool _down{ false };
    float _dx{ 0.0f };
    float _dy{ 0.0f };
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

    auto collect() -> sproto::MoveIntentSct {
        const auto events = _events.tryPopBatch( d_inputEventCapacity );

        auto forward{ false };
        auto back{ false };
        auto moveLeft{ false };
        auto moveRight{ false };
        auto speedKey{ false };
        auto pitch{ 0.0f };
        auto yaw{ 0.0f };

        for ( const auto& event : events ) {
            if ( event._type == InputEventType::KEY ) {
                switch ( event._key ) {
                    case KeyCode{ 'w' }: {
                        forward = event._down;
                        break;
                    }

                    case KeyCode{ 's' }: {
                        back = event._down;
                        break;
                    }

                    case KeyCode{ 'a' }: {
                        moveLeft = event._down;
                        break;
                    }

                    case KeyCode{ 'd' }: {
                        moveRight = event._down;
                        break;
                    }

                    case KeyCode::SHIFT: {
                        speedKey = event._down;
                        break;
                    }

                    default: {
                        break;
                    }
                }

                // Untracked keys (console/UI concerns) are silently ignored.
            } else {
                yaw -= event._dx * d_mouseSensitivity;
                pitch -= event._dy * d_mouseSensitivity;

                // Clamp per event: batch-level clamping would differ when
                // intermediate sums overshoot and return.
                if ( pitch > d_maxPitch ) {
                    pitch = d_maxPitch;
                }

                if ( pitch < d_minPitch ) {
                    pitch = d_minPitch;
                }
            }
        }

        const auto intent = sproto::MoveIntentSct{ ._forward = forward,
                                                   ._back = back,
                                                   ._moveLeft = moveLeft,
                                                   ._moveRight = moveRight,
                                                   ._speedKey = speedKey,
                                                   ._viewAngles = { pitch, yaw, 0.0f } };
        return intent;
    }

public:
    InputTarget _inputTarget{ InputTarget::GAME };

    common::SPSCRingBuffer<InputEventSct> _events{ d_inputEventCapacity };
};

}  // namespace tire
