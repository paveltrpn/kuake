module;

#include <cstdlib>
#include <memory>
#include <optional>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <span>

#include <GLFW/glfw3.h>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

export module client : client;

import engcontrol;
import common;
import context;
import graph;
import log;
import pak;
import program;
import transport;
import time;
import console;
import protocol;

import : keys;
import : input;
import : render;
import : sessiondef;

namespace tire {

enum class KlientStateEnum {
    ALONE,
    HANDHAKE_DONE,
};

// ============================================================================
// ============== KuakeClient =================================================
// ============================================================================

export struct KuakeClient final
    : tire::Render
    , tire::Input {
    KuakeClient( const KuakeClient& other ) = delete;
    KuakeClient( KuakeClient&& other ) = delete;
    auto operator=( const KuakeClient& other ) -> KuakeClient& = delete;
    auto operator=( KuakeClient&& other ) -> KuakeClient& = delete;

    KuakeClient( int argc, char** argv ) {
        parseCmdLineArgs( argc, argv );

        tire::EngControl::addCommand( "quit", [this]( const tire::CmdArgs& args ) -> void {
            //
            _isRun = false;
        } );

        // Default id directory can only be resolved after EngControl init.
        kDefaultIdPath = tire::EngControl::basePath() / "id1";

        initWindowAndContext();

        // Initialize Console object. At this point vulkan context
        // must exist.
        try {
            _console = std::make_shared<tire::Console>();
        } catch ( const std::runtime_error& e ) {
            tire::log::fatal( "Exception thrown while creating ui:\n{}", e.what() );
        }

        initWindowCallbacks();
    }

    ~KuakeClient() {
        _console.reset();
        _scene.reset();

        tire::Context::instance().releaseContext();

        terminateWindow();
    }

    auto loop() -> void;

private:
    // Framework (i.e. SDL) input.
    // void IN_SendKeyEvents {
    //
    //      Key_EventWithKeycode(); // keys.c
    //
    // }
    auto eventWithKeycode( tire::KeyCode key, bool down, int keycode ) -> void override;
    auto mouseMotion( int dx, int dy ) -> void override;

    auto sendKeyEvents() -> void;

    // Render interface entry points, implemented in the hostframe partition.
    auto preLoop() -> void override;
    auto updateScreen() -> void override;
    auto postLoop() -> void override;
    auto attachScene( std::shared_ptr<tire::Scene> scene ) -> void override;

    // GLFW related.
    auto initWindowAndContext() -> void;
    auto initWindowCallbacks() -> void;

    auto pollEvents() -> void;
    auto windowShouldClose() -> void;
    auto terminateWindow() -> void;

    // Runs every frame alongside the render loop: sends keepalives on the
    // fixed delay while the session is connected and drains received
    // keepalives.
    auto readFromServer() -> void;

    // Update client state according to latest server data.
    auto updateState( std::span<std::byte> payload ) -> void;

    // Sends the connection handshake request once per session, only when
    // the transport is connected and the client is still alone. TCP needs
    // no resend, a failed queue attempt retries on the next frame.
    auto sendHandshake() -> void;

    // Utility function that sends keep alive in some period.
    auto sendKeepAlive() -> void;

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

            tire::log::warning( "client: unknown command line argument \"{}\"", arg );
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

    KlientStateEnum _networkState{ KlientStateEnum::ALONE };

    // Send-once guard for the handshake request; a non-zero trySend keeps
    // it false and the next frame retries.
    bool _handshakeSent{ false };

    GLFWwindow* _window{};
    GLFWmonitor* _monitor{};

    // Scene.
    std::shared_ptr<tire::Scene> _scene{};

    // Console.
    std::shared_ptr<tire::Console> _console{};

    std::optional<std::string> _id1Path{ std::nullopt };
    std::string kDefaultIdPath{};
    bool _listPakEntries{ false };

    // Time reading of the last keepalive received from the server (cl.mtime[0]
    // parity); only the game loop writes it.
    float _lastKeepaliveTime{};

    // Time reading of the last keepalive sent to the server; the game loop
    // paces the next send against it.
    float _lastKeepaliveSentTime{};

    // Total keepalives received from the server, for the log counter.
    size_t _keepaliveCount{};

    // Guards the one-shot terminal session failure log.
    bool _failureLogged{ false };

    // Persistent outgoing message buffer: reused for every send, no
    // per-send payload allocation on the game plane.
    common::SendBuffer _sendBuffer{};

    // Server connection owned by the transport session layer; its uv-thread
    // coroutines are joined by the destructor before the scheduler shuts
    // down, since this object dies in main before Scheduler::shutdown().
    tire::NetSession _session{};
};

}  // namespace tire
