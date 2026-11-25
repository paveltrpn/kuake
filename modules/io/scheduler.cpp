
module;

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <uv.h>

export module io : scheduler;

import log;

namespace tire {

export struct TimeoutAwaitable;

export struct FileOpenAwaitable;
export struct FileWatchAwaitable;

export struct TcpConnection;
export struct TcpListener;
export struct TcpConnectAwaitable;
export struct TcpListenAwaitable;
export struct TcpAcceptAwaitable;
export struct TcpReadAwaitable;
export struct TcpWriteAwaitable;

export struct Process;

// ======================================================================================
// ==================== Scheduler =======================================================
// ======================================================================================

export struct Scheduler final {
public:
    friend struct TimeoutAwaitable;

    friend struct FileOpenAwaitable;
    friend struct FileWatchAwaitable;

    friend struct TcpConnectAwaitable;
    friend struct TcpListenAwaitable;
    friend struct TcpAcceptAwaitable;
    friend struct TcpReadAwaitable;
    friend struct TcpWriteAwaitable;

    friend struct Process;

    Scheduler();

    Scheduler( const Scheduler& other ) = delete;
    Scheduler( Scheduler&& other ) = delete;

    auto operator=( const Scheduler& other ) -> Scheduler& = delete;
    auto operator=( Scheduler&& other ) -> Scheduler& = delete;

    static auto init() -> void {
        if ( _initSuccess ) {
            // NOTE: warning
            log::warning( "Scheduler singleton already initialized. Ignoring new arguments." );
        }

        std::call_once( _initFlag, [&]() -> void {
            _instance.store( new Scheduler() );
            _initSuccess = true;
        } );
    }

    [[nodiscard]]
    static auto ptr() -> Scheduler* {
        const auto ptr = _instance.load();

        if ( !ptr ) {
            throw std::runtime_error(
                "Scheduler singleton must be initialized via init() before retrieving a instance." );
        }

        return ptr;
    }

    [[nodiscard]]
    static auto instance() -> Scheduler& {
        return *Scheduler::ptr();
    }

    // Destroy after all pending coroutine frames have completed and TCP handles have closed.
    ~Scheduler();

    // Unref the loop, drain the loop thread and free it, idempotent.
    auto shutdown() -> void;

    // Fire once by timeout.
    auto timeout( uint64_t timeout ) -> TimeoutAwaitable;

    //
    auto openFile( const std::string& path ) -> FileOpenAwaitable;

    //
    auto watchFile( const std::string& path ) -> FileWatchAwaitable;

    // Create a connection handle.
    auto initTcp( int& status ) -> std::shared_ptr<TcpConnection>;

    // Connect to a TCP endpoint.
    auto connect( std::string host, uint16_t port ) -> TcpConnectAwaitable;

    // Start listening for TCP connections.
    auto listen( std::string host, uint16_t port ) -> TcpListenAwaitable;

    // Accept one incoming TCP connection.
    auto accept( const std::shared_ptr<TcpListener>& listener ) -> TcpAcceptAwaitable;

    // Read once from a TCP connection.
    auto read( const std::shared_ptr<TcpConnection>& connection ) -> TcpReadAwaitable;

    // Write bytes to a TCP connection.
    auto write( const std::shared_ptr<TcpConnection>& connection, std::vector<std::byte> bytes ) -> TcpWriteAwaitable;

    // Close a TCP connection during quiescent session teardown.
    auto close( const std::shared_ptr<TcpConnection>& connection ) -> void;

    // Close a TCP listener during quiescent session teardown.
    auto close( const std::shared_ptr<TcpListener>& listener ) -> void;

    // Spawn a child process on the scheduler loop thread.
    auto startProcess( std::string executable, std::string args ) -> std::shared_ptr<Process>;

    // Stop a child process, blocks the caller until it is reaped and handles are closed.
    auto stopProcess( const std::shared_ptr<Process>& process ) -> void;

private:
    static auto asyncCallback( uv_async_t* handle ) -> void;

    auto dequeue() -> std::optional<std::function<void( uv_loop_t* )>>;
    auto stop() -> void;

    // Submit callback to event loop.
    auto schedule( std::function<void( uv_loop_t* )> task ) -> void;

private:
    inline static std::atomic<Scheduler*> _instance{ nullptr };
    inline static std::once_flag _initFlag;
    inline static bool _initSuccess{ false };

private:
    // Это единственный хендл, который живёт всё время работы loop'а и держит uv_run от возврата.
    uv_async_t _asyncWakeup{};
    uv_loop_t* _loop{};

    std::unique_ptr<std::thread> _thread{};
    std::mutex _startupMutex{};
    std::condition_variable _startupCondition{};

    bool _startupComplete{ false };
    int _startupStatus{ 0 };

    std::mutex _jobMutex{};
    std::deque<std::function<void( uv_loop_t* )>> _jobs{};

    // Set after the final unref job is enqueued, schedule() drops jobs past it.
    std::atomic<bool> _shutdown{ false };

    std::once_flag _shutdownFlag{};
};

Scheduler::Scheduler()
    : _loop{ static_cast<uv_loop_t*>( std::malloc( sizeof( uv_loop_t ) ) ) } {
    if ( _loop == nullptr ) {
        throw std::bad_alloc{};
    }

    _thread = std::make_unique<std::thread>( [this]() -> void {
        auto status = uv_loop_init( _loop );
        auto loopInitialized = status == 0;

        if ( status == 0 ) {
            _asyncWakeup.data = this;
            status = uv_async_init( _loop, &_asyncWakeup, asyncCallback );
        }

        {
            const std::scoped_lock lock{ _startupMutex };
            _startupStatus = status;
            _startupComplete = true;
        }

        _startupCondition.notify_one();

        if ( status != 0 ) {
            if ( loopInitialized ) {
                uv_loop_close( _loop );
            }

            return;
        }

        // Далее стандартная идиома корректного завершения libuv loop:
        // первый uv_run — рабочая фаза...
        uv_run( _loop, UV_RUN_DEFAULT );

        if ( !uv_is_closing( reinterpret_cast<uv_handle_t*>( &_asyncWakeup ) ) ) {
            uv_close( reinterpret_cast<uv_handle_t*>( &_asyncWakeup ), nullptr );
        }

        // ... второй uv_run — фаза «сброса» pending close-колбэков.
        uv_run( _loop, UV_RUN_DEFAULT );

        const auto closeStatus = uv_loop_close( _loop );
        if ( closeStatus != 0 ) {
            // NOTE: error
            log::error( "Failed to close libuv loop: {}", uv_strerror( closeStatus ) );
        }
    } );

    std::unique_lock lock{ _startupMutex };

    // Sleep until uv loop thread fully initialzed.
    _startupCondition.wait( lock, [this]() -> bool {
        //
        return _startupComplete;
    } );

    const auto startupStatus = _startupStatus;
    lock.unlock();

    // When uv loop thread fully initialized and error occured - we throw!.
    if ( startupStatus != 0 ) {
        _thread->join();

        std::free( _loop );

        _loop = nullptr;

        throw std::runtime_error{ uv_strerror( startupStatus ) };
    }
}

Scheduler::~Scheduler() {
    shutdown();
}

auto Scheduler::shutdown() -> void {
    // Serialize teardown, repeated calls are no-ops.
    std::call_once( _shutdownFlag, [&]() -> void {
        // The final unref job must still be accepted, the job gate closes after it.
        stop();

        // Reject all further jobs, then drain the loop thread.
        _shutdown.store( true );

        _thread->join();

        std::free( _loop );

        _loop = nullptr;
    } );
}

auto Scheduler::asyncCallback( uv_async_t* handle ) -> void {
    auto* context = static_cast<Scheduler*>( handle->data );

    while ( true ) {
        auto item = context->dequeue();

        if ( !item.has_value() ) {
            break;
        }

        try {
            ( *item )( context->_loop );
        } catch ( const std::exception& exception ) {
            // NOTE: error
            log::error( "Scheduled libuv job failed: {}", exception.what() );
        }
    }
}

auto Scheduler::stop() -> void {
    auto unrefTask = [this]( uv_loop_t* ) -> void {
        //
        uv_unref( reinterpret_cast<uv_handle_t*>( &_asyncWakeup ) );
    };

    schedule( std::move( unrefTask ) );
}

auto Scheduler::dequeue() -> std::optional<std::function<void( uv_loop_t* )>> {
    std::scoped_lock lock{ _jobMutex };

    if ( _jobs.empty() ) {
        return std::nullopt;
    }

    auto job = std::move( _jobs.front() );
    _jobs.pop_front();

    return job;
}

auto Scheduler::schedule( std::function<void( uv_loop_t* )> task ) -> void {
    // Past the shutdown gate the loop is being torn down, do not touch it.
    if ( _shutdown.load() ) {
        return;
    }

    {
        std::scoped_lock lock{ _jobMutex };
        _jobs.push_back( std::move( task ) );
    }

    // Wakeup event loop and process task queue.
    // Note that multiple sequenced uv_async_send() calls
    // coalesced into one asyncCallback call on uv loop.
    uv_async_send( &_asyncWakeup );
}

}  // namespace tire
