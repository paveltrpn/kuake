module;

#include <atomic>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <vector>

export module event : event;

import log;

namespace tire {

export enum class KeyAction {
    //
    PRESS,
    RELEASE
};

export enum class MouseButton {
    //
    LEFT,
    MIDDLE,
    RIGHT
};

export enum class WindowEventEnum {
    //
    SHOULD_CLOSE,
    RESIZED,
};

// ============================================================================
// ============== EventBase ===================================================
// ============================================================================

export struct EventBase {
    virtual ~EventBase() = default;
};

// ============================================================================
// ============== EventKey ====================================================
// ============================================================================

export struct EventWindow : public EventBase {
    EventWindow( WindowEventEnum action );
    EventWindow( WindowEventEnum action, int width, int height );

    WindowEventEnum _action{};
    int _width{};
    int _height{};
};

// ============================================================================
// ============== EventKey ====================================================
// ============================================================================

export struct EventKey : public EventBase {
    EventKey( KeyAction action, int key );

    KeyAction _action{};
    int _key{};
};

// ============================================================================
// ============== EventMouse ==================================================
// ============================================================================

export struct EventMouse : public EventBase {
    EventMouse( KeyAction action, MouseButton button );

    KeyAction _action{};
    MouseButton _button{};
};

// ============================================================================
// ============== EventMouseOffset ============================================
// ============================================================================

export struct EventMouseOffset : public EventBase {
    EventMouseOffset( float offsetX, float offsetY );

    float _offsetX{};
    float _offsetY{};
};

export struct EventObserver : public std::enable_shared_from_this<EventObserver> {
    virtual auto handleEvent( std::shared_ptr<EventBase> event ) -> void = 0;
    virtual ~EventObserver() = default;
};

// ============================================================================
// ============== EventEmitter ================================================
// ============================================================================

export struct EventEmitter {
    virtual auto attach( std::weak_ptr<EventObserver> observer ) -> void = 0;
    virtual auto detach( std::weak_ptr<EventObserver> observer ) -> void = 0;
    virtual auto notify( std::shared_ptr<EventBase> event ) -> void = 0;
    virtual ~EventEmitter() = default;
};

// ============================================================================
// ============== GlobalEventEmitter ==========================================
// ============================================================================

export struct GlobalEventEmitter : public EventEmitter {
    GlobalEventEmitter( const GlobalEventEmitter &rhs ) = delete;
    GlobalEventEmitter( GlobalEventEmitter &&rhs ) = delete;
    auto operator=( const GlobalEventEmitter &rhs ) -> GlobalEventEmitter & = delete;
    auto operator=( GlobalEventEmitter &&rhs ) -> GlobalEventEmitter & = delete;

    static auto init() -> void;
    [[nodiscard]] static auto instance() -> GlobalEventEmitter &;

    auto attach( std::weak_ptr<EventObserver> observer ) -> void override;
    auto detach( std::weak_ptr<EventObserver> observer ) -> void override;
    auto notify( std::shared_ptr<EventBase> event ) -> void override;

private:
    GlobalEventEmitter();
    ~GlobalEventEmitter() = default;

    inline static std::atomic<GlobalEventEmitter *> _instance{ nullptr };
    inline static std::once_flag _initFlag;
    inline static bool _initSuccess{ false };

private:
    std::vector<std::weak_ptr<EventObserver>> _observers;
};

EventWindow::EventWindow( WindowEventEnum action )
    : _action{ action } {}

EventWindow::EventWindow( WindowEventEnum action, int width, int height )
    : _action{ action }
    , _width{ width }
    , _height{ height } {}

EventKey::EventKey( KeyAction action, int key )
    : _action{ action }
    , _key{ key } {}

EventMouse::EventMouse( KeyAction action, MouseButton button )
    : _action{ action }
    , _button{ button } {}

EventMouseOffset::EventMouseOffset( float offsetX, float offsetY )
    : _offsetX{ offsetX }
    , _offsetY{ offsetY } {}

GlobalEventEmitter::GlobalEventEmitter() {
}

auto GlobalEventEmitter::init() -> void {
    if ( _initSuccess ) {
        log::error()( "Warning: Singleton already initialized. Ignoring new arguments." );
    }

    std::call_once( _initFlag, [&]() {
        _instance.store( new GlobalEventEmitter{} );
        _initSuccess = true;
    } );
}

auto GlobalEventEmitter::instance() -> GlobalEventEmitter & {
    GlobalEventEmitter *ptr = _instance.load();

    if ( !ptr ) {
        throw std::logic_error( "Singleton must be initialized via init() before calling getInstance()." );
    }
    return *ptr;
}

auto GlobalEventEmitter::attach( std::weak_ptr<EventObserver> observer ) -> void {
    _observers.push_back( observer );
}

auto GlobalEventEmitter::detach( std::weak_ptr<EventObserver> observer ) -> void {
    // auto it = std::find( _observers.begin(), _observers.end(), observer.lock().get() );
    // if ( it != _observers.end() ) {
    //     _observers.erase( it );
    // }
}

auto GlobalEventEmitter::notify( std::shared_ptr<EventBase> event ) -> void {
    for ( auto weakRefObserver : _observers ) {
        auto observer = weakRefObserver.lock();
        observer->handleEvent( event );
    }
}

}  // namespace tire
