module;

#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <memory>
#include <mutex>
#include <optional>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <functional>

#include <signal.h>
#include <uv.h>

#define SURFACE_X11
// #define SURFACE_WAYLAND

#ifdef SURFACE_X11
#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#elifdef SURFACE_WAYLAND
#define GLFW_EXPOSE_NATIVE_WAYLAND
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <wayland-client.h>
#endif

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

export module client : client;

import engcontrol;
import context;
import graph;
import log;
import mdl;
import pak;
import program;
import render;
import transport;

import : session;
import : testscene;

// ============================================================================
// ============== KuakeClient =================================================
// ============================================================================

export struct KuakeClient final : tire::Servant {
    KuakeClient( const KuakeClient& other ) = delete;
    KuakeClient( KuakeClient&& other ) = delete;
    auto operator=( const KuakeClient& other ) -> KuakeClient& = delete;
    auto operator=( KuakeClient&& other ) -> KuakeClient& = delete;

    KuakeClient( int argc, char** argv )
        : _bridge{ std::make_unique<tire::TcpBridge>() } {
        parseCmdLineArgs( argc, argv );

        // Initialize EngControl singleton.
        tire::EngControl::init();

        tire::EngControl::addCommand( "quit", [this]() -> void {
            //
            _isRun = false;
        } );

        // Default id directory can only be resolved after EngControl init.
        kDefaultIdPath = tire::EngControl::basePath() / "id1";

        initGlfwContextAndRender();
    }

    ~KuakeClient() {
        _render.reset();

        tire::Context::instance().releaseContext();

        glfwDestroyWindow( _window );
        glfwTerminate();
    }

    auto initGlfwContextAndRender() -> void {
        if ( glfwInit() != GLFW_TRUE ) {
            tire::log::fatal()( "glfw init faild!" );
        }

        glfwSetErrorCallback( []( int, const char* err_str ) -> void {
            //
            tire::log::error()( "GLFW Error: {}", err_str );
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
            tire::log::fatal()( "glfw window create faild!" );
        }

#ifdef SURFACE_X11
        tire::log::info()( "glfw platform X11 is used!" );

        const auto display = glfwGetX11Display();
        const auto window = glfwGetX11Window( _window );

        // Initialize Context sinleton.
        tire::Context::init( width, height, display, window );

        glfwSetWindowPos( _window, posx, posy );
#elifdef SURFACE_WAYLAND
        tire::log::info()( "glfw platform WAYLAND is used!" );

        const auto display = glfwGetWaylandDisplay();
        const auto surface = glfwGetWaylandWindow( window_ );

        // Initialize Context sinleton.
        tire::Context::init( width, height, display, surface );
#endif

        // Initialize render object.
        _render = std::make_shared<tire::RenderVK>();

        glfwSetWindowUserPointer( _window, this );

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

            // if ( action == GLFW_RELEASE ) {
            //     auto event = std::make_shared<tire::EventKey>( tire::KeyAction::RELEASE, key );
            //     tire::GlobalEventEmitter::instance().notify( std::move( event ) );
            // }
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
            // const auto rndrHandle = static_cast<tire::RenderVK*>( glfwGetWindowUserPointer( window ) );

            // if ( !rndrHandle->holdMouse() ) {
            //     return;
            // }

            // int width{};
            // int height{};

            // glfwGetWindowSize( window, &width, &height );

            // const auto centerX = static_cast<double>( width ) * 0.5;
            // const auto centerY = static_cast<double>( height ) * 0.5;

            // auto event = std::make_shared<tire::EventMouseOffset>( static_cast<float>( posX - centerX ),
            //                                                        static_cast<float>( centerY - posY ) );
            // tire::GlobalEventEmitter::instance().notify( std::move( event ) );
        } );

        glfwSetCursorEnterCallback( _window, []( GLFWwindow* window, int entered ) -> void {

        } );
    }

    auto loop() -> void {
        // Minimal usage example: spawn the default ks server with no
        // arguments, the net session below absorbs its startup latency.
        startLocalServer( "" );

        _session = runNetSession( *_bridge, _sessionCompletion );
        _session.start();

        // All pak work happens here, before the render loop: every *.pak
        // file from the id directory is loaded at startup and the mdl test
        // scene is built from it. The id directory defaults to
        // basePath()/id1 and can be overridden with --id_dir.
        auto idDir = kDefaultIdPath;

        if ( _id1Path.has_value() ) {
            idDir = _id1Path.value();
        }

        auto paks = std::make_shared<tire::PakCollection>( idDir );

        if ( _listPakEntries ) {
            listPakEntries( paks );
        }

        auto scene = mdlScene( paks );

        _render->attachScene( std::move( scene ) );

        _render->preLoop();

        while ( _isRun ) {
            if ( _render->holdMouse() ) {
                if ( !_cursorCaptured ) {
                    glfwSetInputMode( _window, GLFW_CURSOR, GLFW_CURSOR_HIDDEN );
                    _cursorCaptured = true;
                }

                int width{};
                int height{};

                glfwGetWindowSize( _window, &width, &height );

                glfwSetCursorPos( _window, static_cast<double>( width ) * 0.5, static_cast<double>( height ) * 0.5 );
            } else {
                if ( _cursorCaptured ) {
                    glfwSetInputMode( _window, GLFW_CURSOR, GLFW_CURSOR_NORMAL );
                    _cursorCaptured = false;
                }
            }

            glfwPollEvents();

            pumpServerLoop();

            tire::EngControl::execute();

            _render->frame();
        }

        glfwSetWindowShouldClose( _window, GLFW_TRUE );

        _render->postLoop();

        _bridge->close();

        std::unique_lock lock{ _sessionCompletion._mutex };
        _sessionCompletion._condition.wait( lock, [this]() -> bool {
            //
            return _sessionCompletion._finished;
        } );
        lock.unlock();

        if ( _session.exception() ) {
            tire::log::error()( "kc: network session terminated by exception" );
        }

        // Join the event loop thread before the completed session frame is
        // destroyed by ~Task: the coroutine now runs to completion on that thread.
        _bridge.reset();

        killLocalServer();
    }

    // Spawn the ks server executable next to this executable as a child
    // process on the libuv default loop. The argument string is tokenized on
    // whitespace and appended to the server argv.
    //
    // Precondition - always call on start of client, assume that client process
    // never been started before.
    auto startLocalServer( std::string args ) -> void {
        const auto serverPath = std::filesystem::read_symlink( "/proc/self/exe" ).parent_path() / "ks";

        if ( !std::filesystem::exists( serverPath ) ) {
            tire::log::error()( "kc: server executable not found: {}", serverPath.string() );

            return;
        }

        auto tokens = std::vector<std::string>{};
        tokens.push_back( serverPath.string() );

        auto view = std::string_view{ args };

        while ( true ) {
            const auto start = view.find_first_not_of( " \t\n\r\f\v" );

            if ( start == std::string_view::npos ) {
                break;
            }

            view.remove_prefix( start );

            const auto end = view.find_first_of( " \t\n\r\f\v" );

            if ( end == std::string_view::npos ) {
                tokens.push_back( std::string{ view } );

                break;
            }

            tokens.push_back( std::string{ view.substr( 0, end ) } );
            view.remove_prefix( end );
        }

        // libuv may write into the argument strings in place, so the
        // writable std::string storage must outlive the uv_spawn call.
        auto argv = std::vector<char*>{};
        argv.reserve( tokens.size() + 1 );

        for ( const auto& token : tokens ) {
            argv.push_back( const_cast<char*>( token.c_str() ) );
        }

        argv.push_back( nullptr );

        uv_stdio_container_t stdio[3]{};

        stdio[0].flags = UV_IGNORE;
        stdio[1].flags = UV_IGNORE;
        stdio[2].flags = UV_IGNORE;

        uv_process_options_t options{};

        options.file = tokens.front().c_str();
        options.args = argv.data();

        const auto exitCallback = []( uv_process_t* handle, int64_t exitStatus, int termSignal ) -> void {
            auto* client = static_cast<KuakeClient*>( handle->data );

            client->_serverRunning = false;
            client->_serverExited = true;

            tire::log::info()( "kc: server process exited with code {} / signal {}", exitStatus, termSignal );
        };

        options.exit_cb = exitCallback;
        options.stdio_count = 3;
        options.stdio = stdio;
        options.flags = 0;

        _process.data = this;

        const auto status = uv_spawn( _localServerloop, &_process, &options );

        if ( status != 0 ) {
            tire::log::error()( "kc: uv_spawn failed: {}", uv_strerror( status ) );

            return;
        }

        _processValid = true;
        _serverRunning = true;
        _serverExited = false;

        tire::log::info()( "kc: spawned server process \"{}\" with args \"{}\"", serverPath.string(), args );
    }

    auto killLocalServer() -> void {
        if ( _serverRunning ) {
            tire::log::info()( "kc: sending SIGTERM to server process" );

            uv_process_kill( &_process, SIGTERM );

            // One-shot escalation timer: if the server ignores SIGTERM it is
            // killed with SIGKILL after the grace period, so the reap loop
            // below always terminates.
            uv_timer_init( _localServerloop, &_killTimer );
            _killTimer.data = this;

            const auto killTimerCallback = []( uv_timer_t* handle ) -> void {
                auto* client = static_cast<KuakeClient*>( handle->data );

                if ( client->_serverRunning ) {
                    tire::log::warning()( "kc: server process ignored SIGTERM, escalating to SIGKILL" );

                    uv_process_kill( &( client->_process ), SIGKILL );
                }
            };

            uv_timer_start( &_killTimer, killTimerCallback, kTerminateGraceMilliseconds, 0 );
            _killTimerValid = true;

            while ( _serverRunning ) {
                uv_run( _localServerloop, UV_RUN_ONCE );
            }
        }

        if ( _processValid ) {
            uv_close( reinterpret_cast<uv_handle_t*>( &_process ), nullptr );
        }

        if ( _killTimerValid ) {
            uv_timer_stop( &_killTimer );
            uv_close( reinterpret_cast<uv_handle_t*>( &_killTimer ), nullptr );
        }

        // Flush pending close callbacks before closing the loop.
        uv_run( _localServerloop, UV_RUN_ONCE );

        const auto closeStatus = uv_loop_close( _localServerloop );

        if ( closeStatus != 0 ) {
            tire::log::error()( "kc: failed to close uv loop: {}", uv_strerror( closeStatus ) );
        }
    }

    auto pumpServerLoop() -> void {
        // Pump the server process loop: child exit callbacks fire here.
        uv_run( _localServerloop, UV_RUN_NOWAIT );
    }

private:
    auto parseCmdLineArgs( int argc, char** argv ) -> void {
        for ( size_t i{ 1 }; i < static_cast<size_t>( argc ); ++i ) {
            const auto arg = std::string{ argv[i] };

            if ( arg == "--help" ) {
                printHelp();

                std::exit( 0 );
            }

            if ( arg == "--id_dir" ) {
                if ( ( i + 1 ) >= static_cast<size_t>( argc ) ) {
                    throw std::runtime_error( "client: --id_dir requires a path argument" );
                }

                ++i;

                _id1Path = std::string{ argv[i] };

                continue;
            }

            if ( arg == "--paklist" ) {
                _listPakEntries = true;

                continue;
            }

            tire::log::warning()( "client: unknown command line argument \"{}\"", arg );
        }
    }

    auto printHelp() -> void {
        std::println( "usage: kc [options]" );
        std::println( "" );
        std::println( "options:" );
        std::println( "  --id_dir <path>  path to the id1 directory (default: <base_path>/id1)" );
        std::println( "  --paklist        list all pak entries at startup, then run normally" );
        std::println( "  --help           print this help and exit" );
    }

    auto listPakEntries( const std::shared_ptr<tire::PakCollection>& paks ) -> void {
        for ( const auto& pak : paks->paks() ) {
            const auto entries = pak->entries();

            std::println( "pak: {} ({} entries)", pak->path().string(), entries.size() );

            for ( const auto& entry : entries ) {
                std::println( "  {} ({} bytes)", entry._name, entry._size );
            }
        }
    }

private:
    bool _isRun{ true };

    GLFWwindow* _window{};
    GLFWmonitor* _monitor{};

    // window properties
    int _posx{};
    int _posy{};
    int _width{ 1024 };
    int _height{ 1024 };

    std::shared_ptr<tire::RenderVK> _render;

    bool _cursorCaptured{ false };

    std::string kDefaultIdPath{};

    std::optional<std::string> _id1Path{ std::nullopt };
    bool _listPakEntries{ false };

    // Server conection bridge.
    //
    // The network session runs on the bridge's own libuv thread, the
    // render loop below is untouched by it.
    std::unique_ptr<tire::TcpBridge> _bridge{};
    tire::Task<int> _session{};
    ClientSessionCompletion _sessionCompletion{};

    // Server child process state, driven on the libuv default loop.
    uv_loop_t* _localServerloop = uv_default_loop();
    uv_process_t _process{};
    uv_timer_t _killTimer{};

    bool _processValid{ false };
    bool _killTimerValid{ false };
    bool _serverRunning{ false };
    bool _serverExited{ true };

private:
    static constexpr uint64_t kTerminateGraceMilliseconds{ 500 };
};
