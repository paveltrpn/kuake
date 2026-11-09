
#pragma

namespace tire {

enum class KeyAction {
    //
    PRESS,
    RELEASE
};

enum class MouseButton {
    //
    LEFT,
    MIDDLE,
    RIGHT
};

enum class WindowEventEnum {
    //
    SHOULD_CLOSE,
    RESIZED,
};

// ============================================================================
// ============== EventBase ===================================================
// ============================================================================

struct EventBase {
    virtual ~EventBase() = default;
};

// ============================================================================
// ============== EventKey ====================================================
// ============================================================================

struct EventWindow : public EventBase {
    EventWindow( WindowEventEnum action )
        : _action{ action } {}

    EventWindow( WindowEventEnum action, int width, int height )
        : _action{ action }
        , _width{ width }
        , _height{ height } {}

    WindowEventEnum _action{};
    int _width{};
    int _height{};
};

// ============================================================================
// ============== EventKey ====================================================
// ============================================================================

struct EventKey : public EventBase {
    EventKey( KeyAction action, int key )
        : _action{ action }
        , _key{ key } {}

    KeyAction _action{};
    int _key{};
};

// ============================================================================
// ============== EventMouse ==================================================
// ============================================================================

struct EventMouse : public EventBase {
    KeyAction _action;
    MouseButton _button;
};

}  // namespace tire
