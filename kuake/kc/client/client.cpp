module;

#include <memory>
#include <print>

#include <GLFW/glfw3.h>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

export module client : client;

import engcontrol;
import common;
import context;
import log;
import fileres;
import program;
import transport;
import time;
import console;
import protocol;
import level;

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

    KuakeClient( std::shared_ptr<tire::Storage> paks, bool alone, bool noGrub, std::optional<std::string> execString )
        : _paks{ std::move( paks ) }
        , _isImAlone{ alone }
        , _noGrub{ noGrub } {
        //
        try {
            initWindowAndContext();
        } catch ( const exception::bad_value& e ) {
            log::error( "error durning window initialization: {}\n", e.what() );

            throw exception::fatal{ "terminate" };
        }

        initWindowCallbacks();

        // At this point and further vulkan context
        // must exist.

        // Initialize the level. The pipelines are built here, the vulkan
        // context must exist at this point.
        _level = std::make_shared<LevelClient>( _paks );

        // Initialize Console object.
        try {
            _console = std::make_shared<tire::Console>();
        } catch ( const exception::bad_value& e ) {
            log::error( "exception thrown while creating Console:\n{}", e.what() );

            throw exception::fatal{ "terminate" };
        }

        // Init commands.
        //
        // Add `quit`
        tire::EngineControl::addCommand( "quit", [this]( const tire::CmdArgs& args ) -> void {
            //
            std::println( "Quit request..." );
            _isRun = false;
        } );

        // Add `paklist`
        //
        // List loaded pak files.
        // call: $ paklist {_noargs_}
        tire::EngineControl::addCommand( "paklist", [this]( const tire::CmdArgs& args ) -> void {
            for ( const auto& [name, entryCount] : _paks->paks() ) {
                std::println( "pak: {} ({} entries)", name, entryCount );
            }
        } );

        // Add `con_clear`
        //
        tire::EngineControl::addCommand( "conclear", [this]( const tire::CmdArgs& args ) -> void {
            //
            _console->clearBacklog();
            std::println( "Console backlog cleared." );
        } );

        // Add `listpakentries`
        //
        // List pak entries of particular pak file.
        // call: $ listpakentries {pakname}
        tire::EngineControl::addCommand( "listpakentries", [this]( const tire::CmdArgs& args ) -> void {
            if ( args.argc() < 2 ) {
                tire::log::warning( "listpakentries usage: listpakentries <pakname>" );

                return;
            }

            const auto entries = _paks->entries( args.argv( 1 ) );

            if ( !entries.has_value() ) {
                tire::log::warning( "pak \"{}\" is not loaded", args.argv( 1 ) );

                return;
            }

            for ( const auto& entry : entries.value() ) {
                std::println( "  {}", entry );
            }
        } );

        // Add `connect`
        //
        // Connect to server. By now with defalult host:port.
        tire::EngineControl::addCommand( "connect", [this]( const tire::CmdArgs& args ) -> void {
            //
            if ( _session.status() >= NetSessionStatus::CONNECTING ) {
                log::warning( "connect is not allowed, sesion is started..." );
                return;
            }

            log::info( "try connect to {}:{}...", sproto::d_serverHost, sproto::d_serverPort );
            _session.startClient( std::string{ sproto::d_serverHost }, sproto::d_serverPort );
        } );

        // Add `disconnect`
        //
        // Abort active connection.
        tire::EngineControl::addCommand( "disconnect", [this]( const tire::CmdArgs& args ) -> void {
            //
            if ( _session.status() < NetSessionStatus::CONNECTING ) {
                log::warning( "sesstion is not active!" );
                return;
            }

            log::info( "disconnect from {}:{}", sproto::d_serverHost, sproto::d_serverPort );
            _session.haltClient();
        } );
    }

    ~KuakeClient() {
        _console.reset();
        _level.reset();

        Context::instance().releaseContext();

        terminateWindow();
    }

    auto loop() -> void;

private:
    // Input interface.
    //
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
    auto updateScreen() -> void override;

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
    auto sendKeepAlive( double now ) -> void;

private:
    bool _isRun{ true };

    bool _isImAlone{};

    bool _noGrub{};

    GLFWwindow* _window{};
    GLFWmonitor* _monitor{};

    // Server connection owned by the transport session layer; its uv-thread
    // coroutines are joined by the destructor before the scheduler shuts
    // down, since this object dies in main before Scheduler::shutdown().
    tire::NetSession _session{};

    // Client state data.
    sproto::ClientState _clientState{};

    //
    std::optional<sproto::PeerToPeerState> _ptpState{ std::nullopt };

    // Pak files storage.
    std::shared_ptr<tire::Storage> _paks{};

    // The loaded level.
    std::shared_ptr<LevelClient> _level{};

    // Console.
    std::shared_ptr<tire::Console> _console{};
};

}  // namespace tire
