module;

#include <array>
#include <print>

export module client : input;

import console;
import common;
import protocol;
import algebra;

import : keys;

namespace tire {

using namespace algebra;

constexpr auto d_inputEventCapacity = int{ 256 };

// TODO: this must be cvars.
constexpr auto d_mouseSensitivity = float{ 0.022f };
constexpr auto d_maxPitch = float{ 80.0f };
constexpr auto d_minPitch = float{ -80.0f };

// Tracked input destination for key events.
export enum class InputTarget {
    //
    GAME,
    CONSOLE,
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

            default: {
                _inputTarget = InputTarget::GAME;
                return;
            }
        }
    }

    // Latches the local view angles from a server snapshot (fixangle
    // parity): the first post-spawn snapshot carries the map spawn yaw,
    // latching it keeps the spawn angle before the first command overwrites
    // the server angles.
    auto setViewAngles( const vector3f& angles ) -> void {
        _pitch = angles[0];
        _yaw = angles[1];
    }

    auto collect() -> sproto::MoveIntentSct {
        const auto events = _events.tryPopBatch( d_inputEventCapacity );

        for ( const auto& event : events ) {
            if ( event._type == InputEventType::KEY ) {
                switch ( event._key ) {
                    case KeyCode{ 'w' }: {
                        _forward = event._down;
                        break;
                    }

                    case KeyCode{ 's' }: {
                        _back = event._down;
                        break;
                    }

                    case KeyCode{ 'a' }: {
                        _moveLeft = event._down;
                        break;
                    }

                    case KeyCode{ 'd' }: {
                        _moveRight = event._down;
                        break;
                    }

                    case KeyCode::SHIFT: {
                        _speedKey = event._down;
                        break;
                    }

                    case KeyCode::SPACE: {
                        _jump = event._down;
                        break;
                    }

                    default: {
                        break;
                    }
                }

                // Untracked keys (console/UI concerns) are silently ignored.
            } else {
                _yaw -= event._dx * d_mouseSensitivity;
                _pitch -= event._dy * d_mouseSensitivity;

                // Clamp per event: batch-level clamping would differ when
                // intermediate sums overshoot and return.
                if ( _pitch > d_maxPitch ) {
                    _pitch = d_maxPitch;
                }

                if ( _pitch < d_minPitch ) {
                    _pitch = d_minPitch;
                }
            }
        }

        const auto intent = sproto::MoveIntentSct{ ._forward = _forward,
                                                   ._back = _back,
                                                   ._moveLeft = _moveLeft,
                                                   ._moveRight = _moveRight,
                                                   ._speedKey = _speedKey,
                                                   ._jump = _jump,
                                                   ._viewAngles = { _pitch, _yaw, 0.0f } };
        return intent;
    }

protected:
    auto updateKeyState( KeyCode key, bool down ) -> bool {
        const auto index = static_cast<size_t>( key );

        if ( index >= maxKeys ) {
            return false;
        }

        if ( down ) {
            ++_keyDownCounts[index];
            return true;
        }

        if ( _keyDownCounts[index] > 0 ) {
            --_keyDownCounts[index];
        }

        return true;
    }

    [[nodiscard]]
    auto isKeyDown( KeyCode key ) const -> bool {
        const auto index = static_cast<size_t>( key );
        if ( index >= maxKeys ) {
            return false;
        }

        return _keyDownCounts[index] > 0;
    }

public:
    InputTarget _inputTarget{ InputTarget::GAME };

    common::SPSCRingBuffer<InputEventSct> _events{ d_inputEventCapacity };

private:
    std::array<size_t, maxKeys> _keyDownCounts{};

    bool _forward{ false };
    bool _back{ false };
    bool _moveLeft{ false };
    bool _moveRight{ false };
    bool _speedKey{ false };
    bool _jump{ false };
    float _pitch{ 0.0f };
    float _yaw{ 0.0f };
};

}  // namespace tire
