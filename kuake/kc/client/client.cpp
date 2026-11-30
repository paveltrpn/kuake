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

namespace tire {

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

        // List loaded pak files.
        // call: $ paklist {_noargs_}
        tire::EngControl::addCommand( "paklist", [this]( const tire::CmdArgs& args ) -> void {
            for ( const auto& [name, pak] : _paks->paks() ) {
                std::println( "pak: {} ({} entries)", name, pak->entries().size() );
            }
        } );

        // List pak entries of particular pak file.
        // call: $ listpakentries {pakname}
        tire::EngControl::addCommand( "listpakentries", [this]( const tire::CmdArgs& args ) -> void {
            if ( args.argc() < 2 ) {
                tire::log::warning( "kc: usage: listpakentries <pakname>" );

                return;
            }

            const auto entries = _paks->entries( args.argv( 1 ) );

            if ( !entries.has_value() ) {
                tire::log::warning( "kc: pak \"{}\" is not loaded", args.argv( 1 ) );

                return;
            }

            for ( const auto& entry : entries.value() ) {
                std::println( "  {}", entry );
            }
        } );

        // Default id directory can only be resolved after EngControl init.
        kDefaultIdPath = tire::EngControl::basePath() / "id1";

        // Load every *.pak file from the id directory, defaults to
        // basePath()/id1 and can be overridden with --id_dir. A bad id
        // directory, no paks or a broken palette abort startup right here.
        auto idDir = kDefaultIdPath;

        if ( _id1Path.has_value() ) {
            idDir = _id1Path.value();
        }

        _paks = std::make_shared<tire::PakCollection>( idDir );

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

    // Sends the signon spawn-me request while the signon state is ALONE and
    // moves to SENT on a successful queue attempt, only when the transport
    // is connected. A failed queue attempt stays ALONE and retries on the
    // next frame.
    auto sendSpawnMe() -> void;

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
        // The --paklist startup helper keeps sizes, so it reads the full
        // per-pak entry lists via Pak::entries() instead of the string-only
        // collection view.
        for ( const auto& [name, pak] : paks->paks() ) {
            const auto entries = pak->entries();

            std::println( "pak: {} ({} entries)", name, entries.size() );

            std::println( "  path: {}", pak->path().string() );

            for ( const auto& entry : entries ) {
                std::println( "  {} ({} bytes)", entry._name, entry._size );
            }
        }
    }

private:
    bool _isRun{ true };

    GLFWwindow* _window{};
    GLFWmonitor* _monitor{};

    // Scene.
    std::shared_ptr<tire::Scene> _scene{};

    // Console.
    std::shared_ptr<tire::Console> _console{};

    // Pak files storage.
    std::shared_ptr<tire::PakCollection> _paks{};

    std::optional<std::string> _id1Path{ std::nullopt };
    std::string kDefaultIdPath{};
    bool _listPakEntries{ false };

    sproto::ClientState _clientState{};

    // Server connection owned by the transport session layer; its uv-thread
    // coroutines are joined by the destructor before the scheduler shuts
    // down, since this object dies in main before Scheduler::shutdown().
    tire::NetSession _session{};
};

}  // namespace tire
