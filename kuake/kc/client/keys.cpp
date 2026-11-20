module;

#include <cstddef>
#include <cstdint>

export module client : keys;

namespace tire {

// Number of keycode slots a key binding table can hold.
export inline constexpr size_t maxKeys{ 256 };

// Maximum command line length kept by the key console.
export inline constexpr size_t maxCmdLine{ 256 };

//
// These are the key numbers that should be passed to Key_Event.
//
// DEAR AGENT: leave it as simple enum.
export enum KeyCode : int {
    TAB = 9,
    ENTER = 13,
    ESCAPE = 27,
    SPACE = 32,

    // Normal keys should be passed as lowercased ascii.

    BACKSPACE = 127,
    UPARROW,
    DOWNARROW,
    LEFTARROW,
    RIGHTARROW,

    ALT,
    CTRL,
    SHIFT,
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    F11,
    F12,
    INS,
    DEL,
    PGDN,
    PGUP,
    HOME,
    END,

    KP_NUMLOCK,
    KP_SLASH,
    KP_STAR,
    KP_MINUS,
    KP_HOME,
    KP_UPARROW,
    KP_PGUP,
    KP_PLUS,
    KP_LEFTARROW,
    KP_5,
    KP_RIGHTARROW,
    KP_END,
    KP_DOWNARROW,
    KP_PGDN,
    KP_ENTER,
    KP_INS,
    KP_DEL,

    COMMAND,

    CAPSLOCK,
    SCROLLLOCK,
    PRINTSCREEN,

    //
    // Mouse buttons generate virtual keys.
    //
    MOUSE_BEGIN = 200,
    MOUSE1 = MOUSE_BEGIN,
    MOUSE2,
    MOUSE3,

    // Thumb buttons.
    MOUSE4,
    MOUSE5,

    // JACK: Intellimouse(c) mouse wheel support.
    MWHEELUP,
    MWHEELDOWN,

    MOUSE_END,

    // SDL2 game controller keys.
    // Note: start and back are never actually generated, they are always remapped to ESC/TAB.
    // The values below are only present to make it easier to name these keys in the menus.
    // Per-vendor display names from the original Ironwail key table are not carried over yet.
    GAMEPAD_BEGIN = MOUSE_END,
    START = GAMEPAD_BEGIN,
    BACK,
    LTHUMB,
    RTHUMB,
    LSHOULDER,
    RSHOULDER,
    DPAD_UP,
    DPAD_DOWN,
    DPAD_LEFT,
    DPAD_RIGHT,
    ABUTTON,
    BBUTTON,
    XBUTTON,
    YBUTTON,
    LTRIGGER,
    RTRIGGER,
    MISC1,
    PADDLE1,
    PADDLE2,
    PADDLE3,
    PADDLE4,
    TOUCHPAD,

    // Virtual buttons you get by pressing the alt modifier plus the corresponding normal gamepad button.
    LTHUMB_ALT,
    RTHUMB_ALT,
    LSHOULDER_ALT,
    RSHOULDER_ALT,
    DPAD_UP_ALT,
    DPAD_DOWN_ALT,
    DPAD_LEFT_ALT,
    DPAD_RIGHT_ALT,
    ABUTTON_ALT,
    BBUTTON_ALT,
    XBUTTON_ALT,
    YBUTTON_ALT,
    LTRIGGER_ALT,
    RTRIGGER_ALT,
    MISC1_ALT,
    PADDLE1_ALT,
    PADDLE2_ALT,
    PADDLE3_ALT,
    PADDLE4_ALT,
    TOUCHPAD_ALT,

    GAMEPAD_END,

    GAMEPAD_COUNT = GAMEPAD_END - GAMEPAD_BEGIN,

    PAUSE = GAMEPAD_END,

    COUNT,
};

export enum class KeyDest {
    GAME,
    CONSOLE,
    MESSAGE,
    MENU,
};

//
// Text entry mode, controls char event generation and on-screen keyboard behavior.
//
export enum class TextMode {
    OFF,      // No char events.
    ON,       // Char events, show on-screen keyboard.
    NOPOPUP,  // Char events, don't show on-screen keyboard.
};

export enum class KeyDevice {
    NONE = -1,
    KEYBOARD,
    MOUSE,
    GAMEPAD,
};

// Bit mask over key devices, used to match a key against device classes.
export enum KeyDeviceMask : int32_t {
    NONE = 0,
    KEYBOARD = ( 1 << static_cast<int32_t>( KeyDevice::KEYBOARD ) ),
    MOUSE = ( 1 << static_cast<int32_t>( KeyDevice::MOUSE ) ),
    GAMEPAD = ( 1 << static_cast<int32_t>( KeyDevice::GAMEPAD ) ),
    KEYBOARD_AND_MOUSE = ( KEYBOARD | MOUSE ),
    ANY = -1,
};

}  // namespace tire
