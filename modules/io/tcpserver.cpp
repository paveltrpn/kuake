
module;

#include <cstdint>
#include <coroutine>
#include <expected>
#include <memory>
#include <string>
#include <utility>

#include <uv.h>

export module io : tcpserver;

import : awaitablestate;
import : scheduler;
import : tcpconnection;

namespace tire {

export struct TcpListenAwaitable;
export struct TcpAcceptAwaitable;

export struct TcpListenResult {
    UVStatus _status{ UVStatus::OK };
};

export struct TcpAcceptResult {
    UVStatus _status{ UVStatus::OK };
    std::shared_ptr<TcpConnection> _connection{};
};

// ======================================================================================
// ==================== TcpListener =====================================================
// ======================================================================================

export struct TcpListener final {
    TcpListener() = default;

    TcpListener( const TcpListener& other ) = delete;
    TcpListener( TcpListener&& other ) = delete;

    auto operator=( const TcpListener& other ) -> TcpListener& = delete;
    auto operator=( TcpListener&& other ) -> TcpListener& = delete;

    ~TcpListener() = default;

    [[nodiscard]]
    auto nativeHandle() const -> uv_tcp_t* {
        //
        return const_cast<uv_tcp_t*>( &_handle );
    }

    // Create a listener with an eagerly initialized uv handle.
    static auto create( Scheduler* scheduler ) -> std::expected<std::shared_ptr<TcpListener>, UVStatus> {
        auto listener = std::make_shared<TcpListener>();
        listener->_scheduler = scheduler;

        const auto status = static_cast<UVStatus>( uv_tcp_init( scheduler->loop(), &listener->_handle ) );
        if ( status != UVStatus::OK ) {
            return std::unexpected{ status };
        }

        listener->_initialized = true;
        listener->_lifetime = new std::shared_ptr<TcpListener>{ listener };
        listener->_handle.data = listener->_lifetime;

        return listener;
    }

    Scheduler* _scheduler{ nullptr };
    uv_tcp_t _handle{};
    std::shared_ptr<TcpListener>* _lifetime{ nullptr };
    TcpListenAwaitable* _listenOperation{ nullptr };
    TcpAcceptAwaitable* _acceptOperation{ nullptr };
    bool _initialized{ false };
    bool _closed{ false };
};

auto startListen( TcpListenAwaitable* operation ) -> void;
auto startAccept( TcpAcceptAwaitable* operation ) -> void;
auto closeServer( const std::shared_ptr<TcpListener>& listener ) -> void;

// ======================================================================================
// ==================== TcpListenAwaitable ==============================================
// ======================================================================================

export struct TcpListenAwaitable final : AwaitableState<TcpListenResult> {
    TcpListenAwaitable( Scheduler* scheduler, std::string host, uint16_t port )
        : _scheduler{ scheduler }
        , _host{ std::move( host ) }
        , _port{ port } {
        //
    }

    TcpListenAwaitable( const TcpListenAwaitable& other ) = delete;
    TcpListenAwaitable( TcpListenAwaitable&& other ) = delete;

    auto operator=( const TcpListenAwaitable& other ) -> TcpListenAwaitable& = delete;
    auto operator=( TcpListenAwaitable&& other ) -> TcpListenAwaitable& = delete;

    ~TcpListenAwaitable() = default;

    auto await_ready() noexcept -> bool {
        //
        return false;
    }

    auto await_suspend( std::coroutine_handle<> coroutine ) -> void {
        _coroutine = coroutine;

        _scheduler->schedule( [this]( uv_loop_t* ) -> void {
            //
            startListen( this );
        } );
    }

    auto await_resume() noexcept -> TcpListenResult {
        //
        return _result;
    }

    [[nodiscard]]
    auto listener() const -> std::shared_ptr<TcpListener> {
        //
        return _listener;
    }

    Scheduler* _scheduler{ nullptr };
    std::shared_ptr<TcpListener> _listener{};
    std::string _host{};
    uint16_t _port{ 0 };
};

// ======================================================================================
// ==================== TcpAcceptAwaitable ==============================================
// ======================================================================================

export struct TcpAcceptAwaitable final : AwaitableState<TcpAcceptResult> {
    explicit TcpAcceptAwaitable( const std::shared_ptr<TcpListener>& listener )
        : _listener{ listener } {
        //
    }

    TcpAcceptAwaitable( const TcpAcceptAwaitable& other ) = delete;
    TcpAcceptAwaitable( TcpAcceptAwaitable&& other ) = delete;

    auto operator=( const TcpAcceptAwaitable& other ) -> TcpAcceptAwaitable& = delete;
    auto operator=( TcpAcceptAwaitable&& other ) -> TcpAcceptAwaitable& = delete;

    ~TcpAcceptAwaitable() = default;

    auto await_ready() noexcept -> bool {
        //
        return false;
    }

    auto await_suspend( std::coroutine_handle<> coroutine ) -> void {
        _coroutine = coroutine;

        _listener->_scheduler->schedule( [this]( uv_loop_t* ) -> void {
            //
            startAccept( this );
        } );
    }

    auto await_resume() noexcept -> TcpAcceptResult {
        //
        return std::move( _result );
    }

    std::shared_ptr<TcpListener> _listener{};
};

// Sheduler methods definitions.

auto Scheduler::listen( std::string host, uint16_t port ) -> TcpListenAwaitable {
    //
    return TcpListenAwaitable{ this, std::move( host ), port };
}

auto Scheduler::accept( const std::shared_ptr<TcpListener>& listener ) -> TcpAcceptAwaitable {
    //
    return TcpAcceptAwaitable{ listener };
}

auto Scheduler::close( const std::shared_ptr<TcpListener>& listener ) -> void {
    listener->_scheduler->schedule( [listener]( uv_loop_t* ) -> void {
        //
        closeServer( listener );
    } );
}

// Callbacks.

auto completeListen( TcpListenAwaitable* operation, UVStatus status ) -> void {
    if ( operation == nullptr ) {
        return;
    }

    if ( operation->_listener != nullptr && operation->_listener->_listenOperation == operation ) {
        operation->_listener->_listenOperation = nullptr;
    }

    const auto coroutine = operation->complete( status );
    if ( coroutine ) {
        coroutine.resume();
    }
}

auto completeAccept( TcpAcceptAwaitable* operation, UVStatus status ) -> void {
    if ( operation == nullptr ) {
        return;
    }

    if ( operation->_listener->_acceptOperation == operation ) {
        operation->_listener->_acceptOperation = nullptr;
    }

    const auto coroutine = operation->complete( status );
    if ( coroutine ) {
        coroutine.resume();
    }
}

auto closeServerHandle( const std::shared_ptr<TcpListener>& listener ) -> void {
    if ( !listener->_initialized || uv_is_closing( reinterpret_cast<uv_handle_t*>( &listener->_handle ) ) ) {
        return;
    }

    uv_close( reinterpret_cast<uv_handle_t*>( &listener->_handle ), []( uv_handle_t* handle ) -> void {
        auto* lifetime = static_cast<std::shared_ptr<TcpListener>*>( handle->data );
        auto listener = *lifetime;
        delete lifetime;
        handle->data = nullptr;
        listener->_initialized = false;
    } );
}

auto closeServer( const std::shared_ptr<TcpListener>& listener ) -> void {
    if ( listener->_closed ) {
        return;
    }

    listener->_closed = true;
    closeServerHandle( listener );

    auto* listenOperation = std::exchange( listener->_listenOperation, nullptr );
    auto* acceptOperation = std::exchange( listener->_acceptOperation, nullptr );

    std::coroutine_handle<> listenCoroutine{};
    if ( listenOperation != nullptr ) {
        listenCoroutine = listenOperation->complete( UVStatus::ERROR_CANCELED );
    }

    std::coroutine_handle<> acceptCoroutine{};
    if ( acceptOperation != nullptr ) {
        acceptCoroutine = acceptOperation->complete( UVStatus::ERROR_CANCELED );
    }

    if ( listenCoroutine ) {
        listenCoroutine.resume();
    }
    if ( acceptCoroutine ) {
        acceptCoroutine.resume();
    }
}

auto connectionCallback( uv_stream_t* stream, int status ) -> void {
    auto* lifetime = static_cast<std::shared_ptr<TcpListener>*>( stream->data );
    auto listener = *lifetime;
    auto operation = listener->_acceptOperation;

    const auto connectionStatus = static_cast<UVStatus>( status );
    if ( connectionStatus != UVStatus::OK ) {
        if ( operation != nullptr ) {
            completeAccept( operation, connectionStatus );
        }
        return;
    }

    auto created = TcpConnection::create( listener->_scheduler );
    if ( !created ) {
        if ( operation != nullptr ) {
            completeAccept( operation, created.error() );
        }
        return;
    }

    auto connection = std::move( created.value() );

    const auto acceptStatus =
        static_cast<UVStatus>( uv_accept( stream, reinterpret_cast<uv_stream_t*>( connection->nativeHandle() ) ) );
    if ( operation == nullptr || operation->_completed || acceptStatus != UVStatus::OK ) {
        listener->_scheduler->close( connection );
    }

    if ( operation == nullptr || operation->_completed ) {
        return;
    }

    if ( acceptStatus != UVStatus::OK ) {
        completeAccept( operation, acceptStatus );
        return;
    }

    operation->_result._connection = std::move( connection );
    completeAccept( operation, UVStatus::OK );
}

auto startListen( TcpListenAwaitable* operation ) -> void {
    auto created = TcpListener::create( operation->_scheduler );
    if ( !created ) {
        completeListen( operation, created.error() );
        return;
    }

    auto listener = std::move( created.value() );

    operation->_listener = listener;
    listener->_listenOperation = operation;

    auto status = UVStatus{ UVStatus::OK };
    sockaddr_in address{};
    status = static_cast<UVStatus>( uv_ip4_addr( operation->_host.c_str(), static_cast<int>( operation->_port ), &address ) );

    if ( status == UVStatus::OK ) {
        status = static_cast<UVStatus>( uv_tcp_bind( &listener->_handle, reinterpret_cast<const sockaddr*>( &address ), 0 ) );
    }

    if ( status == UVStatus::OK ) {
        status = static_cast<UVStatus>( uv_listen( reinterpret_cast<uv_stream_t*>( &listener->_handle ), 1, connectionCallback ) );
    }

    if ( status != UVStatus::OK ) {
        listener->_closed = true;
        closeServerHandle( listener );
        completeListen( operation, status );

        return;
    }

    completeListen( operation, UVStatus::OK );
}

auto startAccept( TcpAcceptAwaitable* operation ) -> void {
    auto listener = operation->_listener;

    if ( listener->_closed || !listener->_initialized ) {
        completeAccept( operation, UVStatus::ERROR_CANCELED );
        return;
    }

    if ( listener->_acceptOperation != nullptr ) {
        completeAccept( operation, UVStatus::ERROR_ALREADY );
        return;
    }

    listener->_acceptOperation = operation;
}

}  // namespace tire
