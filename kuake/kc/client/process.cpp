module;

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <uv.h>

export module client : process;

import log;
import io;

namespace tire {

constexpr auto d_terminateGraceMilliseconds = uint64_t{ 500 };

// ======================================================================================
// ==================== Process =========================================================
// ======================================================================================

export struct Process final {
    explicit Process( Scheduler* scheduler )
        : _scheduler{ scheduler } {
        //
    }

    Process( const Process& other ) = delete;
    Process( Process&& other ) = delete;

    auto operator=( const Process& other ) -> Process& = delete;
    auto operator=( Process&& other ) -> Process& = delete;

    ~Process() {
        //
        stop();
    }

    // Spawn the executable with whitespace tokenized arguments as a child process on
    // the scheduler libuv loop thread. Double-quoted tokens keep spaces inside one
    // argument (COM_Parse parity), the quotes are stripped. Spawn errors are logged,
    // never thrown.
    auto start( std::string executable, std::string args ) -> void {
        auto tokens = std::vector<std::string>{};
        tokens.push_back( std::move( executable ) );

        auto view = std::string_view{ args };

        while ( true ) {
            const auto start = view.find_first_not_of( " \t\n\r\f\v" );

            if ( start == std::string_view::npos ) {
                break;
            }

            view.remove_prefix( start );

            // Quoted token: everything up to the closing quote is one
            // argument, an unterminated quote takes the rest of the input.
            if ( view.front() == '"' ) {
                view.remove_prefix( 1 );

                const auto end = view.find( '"' );

                if ( end == std::string_view::npos ) {
                    tokens.emplace_back( view );

                    break;
                }

                tokens.emplace_back( view.substr( 0, end ) );
                view.remove_prefix( end + 1 );

                continue;
            }

            const auto end = view.find_first_of( " \t\n\r\f\v" );

            if ( end == std::string_view::npos ) {
                tokens.emplace_back( view );

                break;
            }

            tokens.emplace_back( view.substr( 0, end ) );
            view.remove_prefix( end );
        }

        {
            const std::scoped_lock lock{ _mutex };

            _spawnRequested = true;
            _closed = false;
        }

        // Argument strings are captured by value into the job so the writable
        // std::string storage outlives the uv_spawn call, libuv may write into
        // them in place.
        _scheduler->schedule( [this, tokens = std::move( tokens ), args = std::move( args )]( uv_loop_t* ) -> void {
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
            options.stdio_count = 3;
            options.stdio = stdio;
            options.flags = 0;

            _process.data = this;

            const auto exitCallback = []( uv_process_t* handle, int64_t exitStatus, int termSignal ) -> void {
                auto* process = static_cast<Process*>( handle->data );

                {
                    const std::scoped_lock lock{ process->_mutex };

                    process->_running = false;
                }

                log::info( "process exited with code {} / signal {}", exitStatus, termSignal );

                process->_condition.notify_all();
            };

            options.exit_cb = exitCallback;

            const auto status = uv_spawn( _scheduler->loop(), &_process, &options );

            if ( status == 0 ) {
                {
                    const std::scoped_lock lock{ _mutex };

                    _spawned = true;
                    _running = true;
                }

                log::info( "spawned process \"{}\" with args \"{}\"", tokens.front(), args );
            } else {
                log::error( "uv_spawn failed: {}", uv_strerror( status ) );
            }

            {
                const std::scoped_lock lock{ _mutex };

                _spawnCompleted = true;
            }

            _condition.notify_all();
        } );
    }

    // Tear the child process down: SIGTERM with SIGKILL escalation after the grace
    // period, block the caller until the child is reaped and both handles are closed.
    // Safe to call more than once.
    auto stop() -> void {
        std::call_once( _stopFlag, [&]() -> void {
            // Wait for the spawn job so the stop before spawn job race cannot touch a
            // not yet spawned handle.
            {
                std::unique_lock lock{ _mutex };

                _condition.wait( lock, [this]() -> bool {
                    //
                    return _spawnCompleted || !_spawnRequested;
                } );
            }

            auto spawned = false;
            auto running = false;

            {
                const std::scoped_lock lock{ _mutex };

                spawned = _spawned;
                running = _running;
            }

            if ( spawned ) {
                if ( running ) {
                    _scheduler->schedule( [this]( uv_loop_t* ) -> void {
                        log::info( "sending SIGTERM to process" );

                        uv_process_kill( &_process, SIGTERM );

                        // One-shot escalation timer: if the child ignores SIGTERM it is
                        // killed with SIGKILL after the grace period, so the reap wait
                        // below always terminates.
                        uv_timer_init( _scheduler->loop(), &_killTimer );
                        _killTimer.data = this;

                        const auto killTimerCallback = []( uv_timer_t* handle ) -> void {
                            auto* process = static_cast<Process*>( handle->data );

                            auto running = false;

                            {
                                const std::scoped_lock lock{ process->_mutex };

                                running = process->_running;
                            }

                            if ( running ) {
                                log::warning( "process ignored SIGTERM, escalating to SIGKILL" );

                                uv_process_kill( &( process->_process ), SIGKILL );
                            }
                        };

                        uv_timer_start( &_killTimer, killTimerCallback, d_terminateGraceMilliseconds, 0 );

                        {
                            const std::scoped_lock lock{ _mutex };

                            _killTimerStarted = true;
                        }
                    } );

                    std::unique_lock lock{ _mutex };

                    _condition.wait( lock, [this]() -> bool {
                        //
                        return !_running;
                    } );
                }

                _scheduler->schedule( [this]( uv_loop_t* ) -> void {
                    {
                        const std::scoped_lock lock{ _mutex };

                        if ( _killTimerStarted ) {
                            _pendingCloses = 2;
                        } else {
                            _pendingCloses = 1;
                        }
                    }

                    if ( _killTimerStarted ) {
                        uv_timer_stop( &_killTimer );

                        uv_close( reinterpret_cast<uv_handle_t*>( &_killTimer ), []( uv_handle_t* handle ) -> void {
                            auto* process = static_cast<Process*>( handle->data );

                            process->handleClosed();
                        } );
                    }

                    uv_close( reinterpret_cast<uv_handle_t*>( &_process ), []( uv_handle_t* handle ) -> void {
                        auto* process = static_cast<Process*>( handle->data );

                        process->handleClosed();
                    } );
                } );

                std::unique_lock lock{ _mutex };

                _condition.wait( lock, [this]() -> bool {
                    //
                    return _closed;
                } );
            }

            {
                const std::scoped_lock lock{ _mutex };

                _stopped = true;
            }
        } );
    }

private:
    // Count one finished close callback, the last one releases the stop wait.
    auto handleClosed() -> void {
        {
            const std::scoped_lock lock{ _mutex };

            --_pendingCloses;

            if ( _pendingCloses != 0 ) {
                return;
            }

            _closed = true;
        }

        _condition.notify_all();
    }

private:
    Scheduler* _scheduler{};

    uv_process_t _process{};
    uv_timer_t _killTimer{};

    std::mutex _mutex{};
    std::condition_variable _condition{};

    std::once_flag _stopFlag{};

    size_t _pendingCloses{ 0 };

    bool _spawnRequested{ false };
    bool _spawnCompleted{ false };
    bool _spawned{ false };
    bool _running{ false };
    bool _killTimerStarted{ false };
    bool _closed{ true };
    bool _stopped{ false };
};

}  // namespace tire
