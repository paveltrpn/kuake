module;

#include <optional>

#define SURFACE_X11
// #define SURFACE_WAYLAND

#include <GLFW/glfw3.h>

#ifdef SURFACE_X11
#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3native.h>
#elifdef SURFACE_WAYLAND
#define GLFW_EXPOSE_NATIVE_WAYLAND
#include <GLFW/glfw3native.h>
#include <wayland-client.h>
#endif

export module client : glfw;

import : keys;

import : client;

namespace tire {

    // Convert a GLFW key code to a quake key code, nullopt for keys quake does not know.
    export auto glfwKeyToKeyCode( int key ) -> std::optional<tire::KeyCode> {
        switch ( key ) {
            case GLFW_KEY_TAB: {
                return tire::KeyCode::TAB;
            }
            case GLFW_KEY_ENTER: {
                return tire::KeyCode::ENTER;
            }
            case GLFW_KEY_ESCAPE: {
                return tire::KeyCode::ESCAPE;
            }
            case GLFW_KEY_SPACE: {
                return tire::KeyCode::SPACE;
            }

                // Normal keys should be passed as lowercased ascii.

            case GLFW_KEY_A: {
                return tire::KeyCode{ 'a' };
            }
            case GLFW_KEY_B: {
                return tire::KeyCode{ 'b' };
            }
            case GLFW_KEY_C: {
                return tire::KeyCode{ 'c' };
            }
            case GLFW_KEY_D: {
                return tire::KeyCode{ 'd' };
            }
            case GLFW_KEY_E: {
                return tire::KeyCode{ 'e' };
            }
            case GLFW_KEY_F: {
                return tire::KeyCode{ 'f' };
            }
            case GLFW_KEY_G: {
                return tire::KeyCode{ 'g' };
            }
            case GLFW_KEY_H: {
                return tire::KeyCode{ 'h' };
            }
            case GLFW_KEY_I: {
                return tire::KeyCode{ 'i' };
            }
            case GLFW_KEY_J: {
                return tire::KeyCode{ 'j' };
            }
            case GLFW_KEY_K: {
                return tire::KeyCode{ 'k' };
            }
            case GLFW_KEY_L: {
                return tire::KeyCode{ 'l' };
            }
            case GLFW_KEY_M: {
                return tire::KeyCode{ 'm' };
            }
            case GLFW_KEY_N: {
                return tire::KeyCode{ 'n' };
            }
            case GLFW_KEY_O: {
                return tire::KeyCode{ 'o' };
            }
            case GLFW_KEY_P: {
                return tire::KeyCode{ 'p' };
            }
            case GLFW_KEY_Q: {
                return tire::KeyCode{ 'q' };
            }
            case GLFW_KEY_R: {
                return tire::KeyCode{ 'r' };
            }
            case GLFW_KEY_S: {
                return tire::KeyCode{ 's' };
            }
            case GLFW_KEY_T: {
                return tire::KeyCode{ 't' };
            }
            case GLFW_KEY_U: {
                return tire::KeyCode{ 'u' };
            }
            case GLFW_KEY_V: {
                return tire::KeyCode{ 'v' };
            }
            case GLFW_KEY_W: {
                return tire::KeyCode{ 'w' };
            }
            case GLFW_KEY_X: {
                return tire::KeyCode{ 'x' };
            }
            case GLFW_KEY_Y: {
                return tire::KeyCode{ 'y' };
            }
            case GLFW_KEY_Z: {
                return tire::KeyCode{ 'z' };
            }

            case GLFW_KEY_1: {
                return tire::KeyCode{ '1' };
            }
            case GLFW_KEY_2: {
                return tire::KeyCode{ '2' };
            }
            case GLFW_KEY_3: {
                return tire::KeyCode{ '3' };
            }
            case GLFW_KEY_4: {
                return tire::KeyCode{ '4' };
            }
            case GLFW_KEY_5: {
                return tire::KeyCode{ '5' };
            }
            case GLFW_KEY_6: {
                return tire::KeyCode{ '6' };
            }
            case GLFW_KEY_7: {
                return tire::KeyCode{ '7' };
            }
            case GLFW_KEY_8: {
                return tire::KeyCode{ '8' };
            }
            case GLFW_KEY_9: {
                return tire::KeyCode{ '9' };
            }
            case GLFW_KEY_0: {
                return tire::KeyCode{ '0' };
            }

            case GLFW_KEY_MINUS: {
                return tire::KeyCode{ '-' };
            }
            case GLFW_KEY_EQUAL: {
                return tire::KeyCode{ '=' };
            }
            case GLFW_KEY_LEFT_BRACKET: {
                return tire::KeyCode{ '[' };
            }
            case GLFW_KEY_RIGHT_BRACKET: {
                return tire::KeyCode{ ']' };
            }
            case GLFW_KEY_BACKSLASH: {
                return tire::KeyCode{ '\\' };
            }
            case GLFW_KEY_WORLD_1: {
                return tire::KeyCode{ '#' };
            }
            case GLFW_KEY_SEMICOLON: {
                return tire::KeyCode{ ';' };
            }
            case GLFW_KEY_APOSTROPHE: {
                return tire::KeyCode{ '\'' };
            }
            case GLFW_KEY_GRAVE_ACCENT: {
                return tire::KeyCode{ '`' };
            }
            case GLFW_KEY_COMMA: {
                return tire::KeyCode{ ',' };
            }
            case GLFW_KEY_PERIOD: {
                return tire::KeyCode{ '.' };
            }
            case GLFW_KEY_SLASH: {
                return tire::KeyCode{ '/' };
            }
            case GLFW_KEY_WORLD_2: {
                return tire::KeyCode{ '\\' };
            }

            case GLFW_KEY_BACKSPACE: {
                return tire::KeyCode::BACKSPACE;
            }
            case GLFW_KEY_UP: {
                return tire::KeyCode::UPARROW;
            }
            case GLFW_KEY_DOWN: {
                return tire::KeyCode::DOWNARROW;
            }
            case GLFW_KEY_LEFT: {
                return tire::KeyCode::LEFTARROW;
            }
            case GLFW_KEY_RIGHT: {
                return tire::KeyCode::RIGHTARROW;
            }

            case GLFW_KEY_LEFT_ALT: {
                return tire::KeyCode::ALT;
            }
            case GLFW_KEY_RIGHT_ALT: {
                return tire::KeyCode::ALT;
            }
            case GLFW_KEY_LEFT_CONTROL: {
                return tire::KeyCode::CTRL;
            }
            case GLFW_KEY_RIGHT_CONTROL: {
                return tire::KeyCode::CTRL;
            }
            case GLFW_KEY_LEFT_SHIFT: {
                return tire::KeyCode::SHIFT;
            }
            case GLFW_KEY_RIGHT_SHIFT: {
                return tire::KeyCode::SHIFT;
            }

            case GLFW_KEY_F1: {
                return tire::KeyCode::F1;
            }
            case GLFW_KEY_F2: {
                return tire::KeyCode::F2;
            }
            case GLFW_KEY_F3: {
                return tire::KeyCode::F3;
            }
            case GLFW_KEY_F4: {
                return tire::KeyCode::F4;
            }
            case GLFW_KEY_F5: {
                return tire::KeyCode::F5;
            }
            case GLFW_KEY_F6: {
                return tire::KeyCode::F6;
            }
            case GLFW_KEY_F7: {
                return tire::KeyCode::F7;
            }
            case GLFW_KEY_F8: {
                return tire::KeyCode::F8;
            }
            case GLFW_KEY_F9: {
                return tire::KeyCode::F9;
            }
            case GLFW_KEY_F10: {
                return tire::KeyCode::F10;
            }
            case GLFW_KEY_F11: {
                return tire::KeyCode::F11;
            }
            case GLFW_KEY_F12: {
                return tire::KeyCode::F12;
            }
            case GLFW_KEY_INSERT: {
                return tire::KeyCode::INS;
            }
            case GLFW_KEY_DELETE: {
                return tire::KeyCode::DEL;
            }
            case GLFW_KEY_PAGE_DOWN: {
                return tire::KeyCode::PGDN;
            }
            case GLFW_KEY_PAGE_UP: {
                return tire::KeyCode::PGUP;
            }
            case GLFW_KEY_HOME: {
                return tire::KeyCode::HOME;
            }
            case GLFW_KEY_END: {
                return tire::KeyCode::END;
            }

            case GLFW_KEY_NUM_LOCK: {
                return tire::KeyCode::KP_NUMLOCK;
            }
            case GLFW_KEY_KP_DIVIDE: {
                return tire::KeyCode::KP_SLASH;
            }
            case GLFW_KEY_KP_MULTIPLY: {
                return tire::KeyCode::KP_STAR;
            }
            case GLFW_KEY_KP_SUBTRACT: {
                return tire::KeyCode::KP_MINUS;
            }
            case GLFW_KEY_KP_7: {
                return tire::KeyCode::KP_HOME;
            }
            case GLFW_KEY_KP_8: {
                return tire::KeyCode::KP_UPARROW;
            }
            case GLFW_KEY_KP_9: {
                return tire::KeyCode::KP_PGUP;
            }
            case GLFW_KEY_KP_ADD: {
                return tire::KeyCode::KP_PLUS;
            }
            case GLFW_KEY_KP_4: {
                return tire::KeyCode::KP_LEFTARROW;
            }
            case GLFW_KEY_KP_5: {
                return tire::KeyCode::KP_5;
            }
            case GLFW_KEY_KP_6: {
                return tire::KeyCode::KP_RIGHTARROW;
            }
            case GLFW_KEY_KP_1: {
                return tire::KeyCode::KP_END;
            }
            case GLFW_KEY_KP_2: {
                return tire::KeyCode::KP_DOWNARROW;
            }
            case GLFW_KEY_KP_3: {
                return tire::KeyCode::KP_PGDN;
            }
            case GLFW_KEY_KP_ENTER: {
                return tire::KeyCode::KP_ENTER;
            }
            case GLFW_KEY_KP_0: {
                return tire::KeyCode::KP_INS;
            }
            case GLFW_KEY_KP_DECIMAL: {
                return tire::KeyCode::KP_DEL;
            }

            case GLFW_KEY_LEFT_SUPER: {
                return tire::KeyCode::COMMAND;
            }
            case GLFW_KEY_RIGHT_SUPER: {
                return tire::KeyCode::COMMAND;
            }

            case GLFW_KEY_CAPS_LOCK: {
                return tire::KeyCode::CAPSLOCK;
            }
            case GLFW_KEY_SCROLL_LOCK: {
                return tire::KeyCode::SCROLLLOCK;
            }

            case GLFW_KEY_PRINT_SCREEN: {
                return tire::KeyCode::PRINTSCREEN;
            }

            case GLFW_KEY_PAUSE: {
                return tire::KeyCode::PAUSE;
            }

            default: {
                return std::nullopt;
            }
        }
    }

    auto KuakeClient::pollEvents() -> void {
        glfwPollEvents();
    }

    auto KuakeClient::windowShouldClose() -> void {
        glfwSetWindowShouldClose( _window, GLFW_TRUE );
    }

    auto KuakeClient::terminateWindow() -> void {
        glfwDestroyWindow( _window );
        glfwTerminate();
    }

    auto KuakeClient::initWindowAndContext() -> void {
        if ( glfwInit() != GLFW_TRUE ) {
            tire::log::fatal( "glfw init faild!" );
        }

        glfwSetErrorCallback( []( int, const char* err_str ) -> void {
            //
            tire::log::error( "GLFW Error: {}", err_str );
        } );

        glfwWindowHint( GLFW_CLIENT_API, GLFW_NO_API );
        glfwWindowHint( GLFW_RESIZABLE, GLFW_FALSE );

        const auto width = tire::EngControl::cvar()->_vid_config_x.asInteger();
        const auto height = tire::EngControl::cvar()->_vid_config_y.asInteger();
        const auto posx = tire::EngControl::cvar()->_vid_window_x.asInteger();
        const auto posy = tire::EngControl::cvar()->_vid_window_y.asInteger();

        const auto windowTitle = tire::EngControl::cvar()->_application_name._string;
        _window = glfwCreateWindow( width, height, windowTitle.c_str(), nullptr, nullptr );

        if ( !_window ) {
            tire::log::fatal( "glfw window create faild!" );
        }

        // Grab the cursor for mouse look: the pointer is hidden and locked
        // to the window, the cursor callback reports raw position deltas.
        glfwSetInputMode( _window, GLFW_CURSOR, GLFW_CURSOR_DISABLED );

    #ifdef SURFACE_X11
        tire::log::info( "glfw platform X11 is used!" );

        const auto display = glfwGetX11Display();
        const auto window = glfwGetX11Window( _window );

        // Initialize Context sinleton.
        tire::Context::init( width, height, display, window );

        glfwSetWindowPos( _window, posx, posy );
    #elifdef SURFACE_WAYLAND
        tire::log::info( "glfw platform WAYLAND is used!" );

        const auto display = glfwGetWaylandDisplay();
        const auto surface = glfwGetWaylandWindow( window_ );

        // Initialize Context sinleton.
        tire::Context::init( width, height, display, surface );
    #endif

        glfwSetWindowUserPointer( _window, this );
    }

    auto KuakeClient::initWindowCallbacks() -> void {
        glfwSetKeyCallback( _window, []( GLFWwindow* window, int key, int scancode, int action, int mods ) -> void {
            if ( action == GLFW_PRESS ) {
                switch ( key ) {
                    case GLFW_KEY_ESCAPE: {
                        tire::EngControl::executeString( "quit quit_pressed", tire::CmdSource::COMMAND );
                        break;
                    }
                    case GLFW_KEY_E: {
                        tire::EngControl::executeString( "echo hello", tire::CmdSource::COMMAND );
                        break;
                    }
                    default: {
                    }
                }
            }

            const auto client = static_cast<KuakeClient*>( glfwGetWindowUserPointer( window ) );

            auto mappedKey = glfwKeyToKeyCode( key );
            if ( !mappedKey.has_value() ) {
                return;
            }
            // NOTE: zeroed scanacode, it may be useful...
            // Releases must reach the queue too. Repeat actions are
            // ignored: the movement keys work on the pressed latch and a
            // held backtick must not re-toggle the console.
            if ( action == GLFW_REPEAT ) {
                return;
            }

            client->eventWithKeycode( mappedKey.value(), action == GLFW_PRESS, 0 );
        } );

        glfwSetMouseButtonCallback( _window, []( GLFWwindow* window, int button, int action, int mods ) -> void {
            // // Only LEFT/MIDDLE/RIGHT (GLFW codes 0..2) are emitted, extra
            // // buttons are filtered out.
            // if ( ( button >= GLFW_MOUSE_BUTTON_LEFT ) && ( button <= GLFW_MOUSE_BUTTON_MIDDLE ) ) {
            //     if ( action == GLFW_PRESS ) {
            //         auto event = std::make_shared<tire::EventMouse>( tire::KeyAction::PRESS,
            //                                                          static_cast<tire::MouseButton>( button ) );
            //         tire::GlobalEventEmitter::instance().notify( std::move( event ) );
            //     }

            //     if ( action == GLFW_RELEASE ) {
            //         auto event = std::make_shared<tire::EventMouse>( tire::KeyAction::RELEASE,
            //                                                          static_cast<tire::MouseButton>( button ) );
            //         tire::GlobalEventEmitter::instance().notify( std::move( event ) );
            //     }
            // }
        } );

        glfwSetWindowCloseCallback( _window, []( GLFWwindow* window ) -> void {
            const auto client = static_cast<KuakeClient*>( glfwGetWindowUserPointer( window ) );
            client->_isRun = false;
        } );

        glfwSetFramebufferSizeCallback( _window, []( GLFWwindow* window, int width, int height ) -> void {
            // auto event = std::make_shared<tire::EventWindow>( tire::WindowEventEnum::RESIZED, width, height );
            // tire::GlobalEventEmitter::instance().notify( std::move( event ) );
        } );

        glfwSetCursorPosCallback( _window, []( GLFWwindow* window, double posX, double posY ) -> void {
            const auto client = static_cast<KuakeClient*>( glfwGetWindowUserPointer( window ) );

            // First callback initializes the tracked position instead of
            // feeding a spurious jump delta from an unknown previous
            // position.
            if ( !client->_cursorTracked ) {
                client->_lastCursorX = posX;
                client->_lastCursorY = posY;
                client->_cursorTracked = true;
                return;
            }

            const auto dx = posX - client->_lastCursorX;
            const auto dy = posY - client->_lastCursorY;

            client->_lastCursorX = posX;
            client->_lastCursorY = posY;

            client->mouseMotion( static_cast<int>( dx ), static_cast<int>( dy ) );
        } );

        glfwSetCursorEnterCallback( _window, []( GLFWwindow* window, int entered ) -> void {

        } );
    }

}  // namespace tire
