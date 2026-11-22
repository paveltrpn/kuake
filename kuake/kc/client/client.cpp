module;

#include <condition_variable>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <optional>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <GLFW/glfw3.h>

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
import process;
import program;
import transport;
import ui;

import : keys;
import : input;
import : render;
import : testscene;
import : sessiondef;
import : timer;

namespace tire {

    // ============================================================================
    // ============== KuakeClient =================================================
    // ============================================================================

    export struct KuakeClient final : tire::Render, tire::Input {
        KuakeClient( const KuakeClient& other ) = delete;
        KuakeClient( KuakeClient&& other ) = delete;
        auto operator=( const KuakeClient& other ) -> KuakeClient& = delete;
        auto operator=( KuakeClient&& other ) -> KuakeClient& = delete;

        KuakeClient( int argc, char** argv ) {
            parseCmdLineArgs( argc, argv );

            // Initialize EngControl singleton.
            tire::EngControl::init();

            tire::EngControl::addCommand( "quit", [this]( const tire::CmdArgs& args ) -> void {
                //
                _isRun = false;
            } );

            // Default id directory can only be resolved after EngControl init.
            kDefaultIdPath = tire::EngControl::basePath() / "id1";

            initWindowAndContext();

            // Initialize UiVK object. At this point vulkan context
            // must exist.
            try {
                _ui = std::make_shared<tire::UiVK>();
            } catch ( const std::runtime_error& e ) {
                tire::log::fatal()( "Exception thrown while creating ui:\n{}", e.what() );
            }

            initWindowCallbacks();
        }

        ~KuakeClient() {
            _ui.reset();

            tire::Context::instance().releaseContext();

            terminateWindow();
        }

        auto loop() -> void {
            // Spawn the default ks server with no
            // arguments, the net session below absorbs its startup latency.
            auto process = tire::Process{};
            process.start( "" );

            // Server conection bridge.
            //
            // The network session runs on the bridge's own libuv thread, the
            // render loop below is untouched by it.
            auto bridge = tire::TcpBridge{};
            auto sessionCompletion = ClientSessionCompletion{};
            auto session = runNetSession( &bridge, &sessionCompletion );
            // TODO: maybe initial suspend never?
            session.start();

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

            attachScene( std::move( scene ) );

            preLoop();

            while ( _isRun ) {
                // glfwSetInputMode( _window, GLFW_CURSOR, GLFW_CURSOR_HIDDEN );
                // glfwGetWindowSize( _window, &width, &height );
                // glfwSetCursorPos( _window, static_cast<double>( width ) * 0.5, static_cast<double>( height ) * 0.5 );
                // glfwSetInputMode( _window, GLFW_CURSOR, GLFW_CURSOR_NORMAL );

                pollEvents();

                process.pump();

                tire::EngControl::execute();

                hostFrame();
            }

            postLoop();

            bridge.close();

            windowShouldClose();

            std::unique_lock lock{ sessionCompletion._mutex };
            sessionCompletion._condition.wait( lock, [&sessionCompletion]() -> bool {
                //
                return sessionCompletion._finished;
            } );
            lock.unlock();

            if ( session.exception() ) {
                tire::log::error()( "kc: network session terminated by exception" );
            }

            // Join the event loop thread before the completed session frame is
            // destroyed by ~Task: the coroutine now runs to completion on that thread.
            // bridge.close();

            process.kill();
        }

    private:
        // Input interface entry points, implemented in the inputhandling partition.
        auto eventWithKeycode( tire::KeyCode key, bool down, int keycode ) -> void override;

        auto mouseMotion( int dx, int dy ) -> void override;

        // Render interface entry points, implemented in the mainloop partition.
        auto preLoop() -> void override;
        auto hostFrame() -> void override;
        auto postLoop() -> void override;
        auto attachScene( std::shared_ptr<tire::Scene> scene ) -> void override;

        // GLFW related.
        auto initWindowAndContext() -> void;
        auto initWindowCallbacks() -> void;

        auto pollEvents() -> void;
        auto windowShouldClose() -> void;
        auto terminateWindow() -> void;

        // Runs alongside the render loop: connects to the ks server with retry,
        // handshakes, then pings every fixed delay and logs each received pong.
        auto runNetSession( tire::TcpBridge* bridge, ClientSessionCompletion* completion ) -> tire::Task<int>;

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

        uint32_t _currentFrame{ 0 };

        // Scene.
        std::shared_ptr<tire::Scene> _scene{};

        // Ui.
        std::shared_ptr<tire::UiVK> _ui{};

        tire::Timer _timer{};

        std::optional<std::string> _id1Path{ std::nullopt };
        std::string kDefaultIdPath{};
        bool _listPakEntries{ false };
    };

}  // namespace tire
