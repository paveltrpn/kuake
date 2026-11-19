module;

#include <string>
#include <filesystem>
#include <format>

#include <uv.h>

module client : process;

import : client;

import log;

// Spawn the ks server executable next to this executable as a child
// process on the libuv default loop. The argument string is tokenized on
// whitespace and appended to the server argv.
//
// Precondition - always call on start of client, assume that client process
// never been started before.
auto KuakeClient::startLocalServer( std::string args ) -> void {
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

auto KuakeClient::killLocalServer() -> void {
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

auto KuakeClient::pumpServerLoop() -> void {
    // Pump the server process loop: child exit callbacks fire here.
    uv_run( _localServerloop, UV_RUN_NOWAIT );
}