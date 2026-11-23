module;

#include <cstdint>
#include <filesystem>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <uv.h>

export module process : process;

import log;

namespace tire {

constexpr uint64_t kTerminateGraceMilliseconds{ 500 };

// ============================================================================
// ============== Process =====================================================
// ============================================================================

export struct Process final {
    Process() {
        const auto status = uv_loop_init( &_loop );

        if ( status != 0 ) {
            throw std::runtime_error{ uv_strerror( status ) };
        }
    }

    Process( const Process& other ) = delete;
    Process( Process&& other ) = delete;

    auto operator=( const Process& other ) -> Process& = delete;
    auto operator=( Process&& other ) -> Process& = delete;

    ~Process() {
        //
        kill();
    }

    // Spawn the ks server executable next to this executable as a child
    // process on the owned libuv loop. The argument string is tokenized on
    // whitespace and appended to the server argv.
    //
    // Precondition - always call on start of client, assume that client process
    // never been started before.
    auto start( std::string args ) -> void {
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
                tokens.emplace_back( view );

                break;
            }

            tokens.emplace_back( view.substr( 0, end ) );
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
            auto* process = static_cast<Process*>( handle->data );

            process->_serverRunning = false;

            tire::log::info()( "kc: server process exited with code {} / signal {}", exitStatus, termSignal );
        };

        options.exit_cb = exitCallback;
        options.stdio_count = 3;
        options.stdio = stdio;
        options.flags = 0;

        _process.data = this;

        const auto status = uv_spawn( &_loop, &_process, &options );

        if ( status != 0 ) {
            tire::log::error()( "kc: uv_spawn failed: {}", uv_strerror( status ) );

            return;
        }

        _processValid = true;
        _serverRunning = true;

        tire::log::info()( "kc: spawned server process \"{}\" with args \"{}\"", serverPath.string(), args );
    }

    // Pump the server process loop: child exit callbacks fire here.
    auto pump() -> void {
        // Pump the server process loop: child exit callbacks fire here.
        uv_run( &_loop, UV_RUN_NOWAIT );
    }

    // Tear the server process down and close the owned libuv loop. Safe to
    // call more than once.
    auto kill() -> void {
        if ( _loopClosed ) {
            return;
        }

        if ( _serverRunning ) {
            tire::log::info()( "kc: sending SIGTERM to server process" );

            uv_process_kill( &_process, SIGTERM );

            // One-shot escalation timer: if the server ignores SIGTERM it is
            // killed with SIGKILL after the grace period, so the reap loop
            // below always terminates.
            uv_timer_init( &_loop, &_killTimer );
            _killTimer.data = this;

            const auto killTimerCallback = []( uv_timer_t* handle ) -> void {
                auto* process = static_cast<Process*>( handle->data );

                if ( process->_serverRunning ) {
                    tire::log::warning()( "kc: server process ignored SIGTERM, escalating to SIGKILL" );

                    uv_process_kill( &( process->_process ), SIGKILL );
                }
            };

            uv_timer_start( &_killTimer, killTimerCallback, kTerminateGraceMilliseconds, 0 );
            _killTimerValid = true;

            while ( _serverRunning ) {
                uv_run( &_loop, UV_RUN_ONCE );
            }
        }

        if ( _processValid ) {
            uv_close( reinterpret_cast<uv_handle_t*>( &_process ), nullptr );

            _processValid = false;
        }

        if ( _killTimerValid ) {
            uv_timer_stop( &_killTimer );
            uv_close( reinterpret_cast<uv_handle_t*>( &_killTimer ), nullptr );

            _killTimerValid = false;
        }

        // Flush pending close callbacks before closing the loop.
        uv_run( &_loop, UV_RUN_ONCE );

        const auto closeStatus = uv_loop_close( &_loop );

        if ( closeStatus != 0 ) {
            tire::log::error()( "kc: failed to close uv loop: {}", uv_strerror( closeStatus ) );
        }

        _loopClosed = true;
    }

private:
    uv_loop_t _loop{};
    uv_process_t _process{};
    uv_timer_t _killTimer{};

    bool _processValid{ false };
    bool _killTimerValid{ false };
    bool _serverRunning{ false };
    bool _loopClosed{ false };
};

}  // namespace tire
