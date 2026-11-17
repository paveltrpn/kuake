module;

#include <condition_variable>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <memory>
#include <mutex>
#include <optional>
#include <print>
#include <stdexcept>
#include <string>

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

import context;
import config;
import event;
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

export struct KuakeClient final {
    KuakeClient( int argc, char** argv ) {
        parseCmdLineArgs( argc, argv );

        // Initialize GlobalEventEmitter singleton.
        tire::GlobalEventEmitter::init();

        // Initialize Config singleton.
        tire::Config::init( "assets/config.cfg" );

        // Default id directory can only be resolved after Config init.
        kDefaultIdPath = tire::Config::instance().basePath() / "id1";

        if ( glfwInit() != GLFW_TRUE ) {
            tire::log::fatal()( "glfw init faild!" );
        }

        glfwSetErrorCallback( []( int, const char* err_str ) -> void {
            //
            tire::log::error()( "GLFW Error: {}", err_str );
        } );

        glfwWindowHint( GLFW_CLIENT_API, GLFW_NO_API );
        glfwWindowHint( GLFW_RESIZABLE, GLFW_TRUE );

        const auto width = tire::Config::instance().get<int>( "vid_config_x" );
        const auto height = tire::Config::instance().get<int>( "vid_config_y" );
        const auto posx = tire::Config::instance().get<int>( "vid_window_x" );
        const auto posy = tire::Config::instance().get<int>( "vid_window_y" );

        const auto windowTitle = tire::Config::instance().get<std::string>( "_application_name" );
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
        // Subscribe.
        tire::GlobalEventEmitter::instance().attach( _render );

        glfwSetWindowUserPointer( _window, _render.get() );

        glfwSetKeyCallback( _window, []( GLFWwindow* window, int key, int scancode, int action, int mods ) -> void {
            const auto rndrHandle = static_cast<tire::RenderVK*>( glfwGetWindowUserPointer( window ) );

            if ( action == GLFW_PRESS ) {
                auto event = std::make_shared<tire::EventKey>( tire::KeyAction::PRESS, key );
                tire::GlobalEventEmitter::instance().notify( std::move( event ) );
            }

            if ( action == GLFW_RELEASE ) {
                auto event = std::make_shared<tire::EventKey>( tire::KeyAction::RELEASE, key );
                tire::GlobalEventEmitter::instance().notify( std::move( event ) );
            }
        } );

        glfwSetMouseButtonCallback( _window, []( GLFWwindow* window, int button, int action, int mods ) -> void {
            // Only LEFT/MIDDLE/RIGHT (GLFW codes 0..2) are emitted, extra
            // buttons are filtered out.
            if ( ( button >= GLFW_MOUSE_BUTTON_LEFT ) && ( button <= GLFW_MOUSE_BUTTON_MIDDLE ) ) {
                if ( action == GLFW_PRESS ) {
                    auto event = std::make_shared<tire::EventMouse>( tire::KeyAction::PRESS,
                                                                     static_cast<tire::MouseButton>( button ) );
                    tire::GlobalEventEmitter::instance().notify( std::move( event ) );
                }

                if ( action == GLFW_RELEASE ) {
                    auto event = std::make_shared<tire::EventMouse>( tire::KeyAction::RELEASE,
                                                                     static_cast<tire::MouseButton>( button ) );
                    tire::GlobalEventEmitter::instance().notify( std::move( event ) );
                }
            }
        } );

        glfwSetWindowCloseCallback( _window, []( GLFWwindow* window ) -> void {
            auto event = std::make_shared<tire::EventWindow>( tire::WindowEventEnum::SHOULD_CLOSE );
            tire::GlobalEventEmitter::instance().notify( std::move( event ) );
        } );

        glfwSetFramebufferSizeCallback( _window, []( GLFWwindow* window, int width, int height ) -> void {
            auto event = std::make_shared<tire::EventWindow>( tire::WindowEventEnum::RESIZED, width, height );
            tire::GlobalEventEmitter::instance().notify( std::move( event ) );
        } );

        glfwSetCursorPosCallback( _window, []( GLFWwindow* window, double posX, double posY ) -> void {
            const auto rndrHandle = static_cast<tire::RenderVK*>( glfwGetWindowUserPointer( window ) );

            if ( !rndrHandle->holdMouse() ) {
                return;
            }

            int width{};
            int height{};

            glfwGetWindowSize( window, &width, &height );

            const auto centerX = static_cast<double>( width ) * 0.5;
            const auto centerY = static_cast<double>( height ) * 0.5;

            auto event = std::make_shared<tire::EventMouseOffset>( static_cast<float>( posX - centerX ),
                                                                   static_cast<float>( centerY - posY ) );
            tire::GlobalEventEmitter::instance().notify( std::move( event ) );
        } );

        glfwSetCursorEnterCallback( _window, []( GLFWwindow* window, int entered ) -> void {

        } );
    }

    KuakeClient( const KuakeClient& other ) = delete;
    KuakeClient( KuakeClient&& other ) = delete;
    auto operator=( const KuakeClient& other ) -> KuakeClient& = delete;
    auto operator=( KuakeClient&& other ) -> KuakeClient& = delete;

    ~KuakeClient() {
        _render.reset();

        tire::Context::instance().releaseContext();

        glfwDestroyWindow( _window );
        glfwTerminate();
    }

    auto loop() -> void {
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

        // The network session runs on the bridge's own libuv thread, the
        // render loop below is untouched by it.
        _bridge = std::make_unique<tire::TcpBridge>();

        _session = runNetSession( *_bridge, _sessionCompletion );
        _session.start();

        while ( _render->isRun() ) {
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

    std::unique_ptr<tire::TcpBridge> _bridge{};
    tire::Task<int> _session{};
    ClientSessionCompletion _sessionCompletion{};
};
