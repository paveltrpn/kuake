
module;

#include <cstdint>
#include <coroutine>
#include <expected>
#include <memory>
#include <string>
#include <utility>

#include <uv.h>

export module io : tcpclient;

import : awaitablestate;
import : scheduler;
import : tcpconnection;

namespace tire {

// ======================================================================================
// ==================== TcpConnectResult ================================================
// ======================================================================================

export struct TcpConnectResult {
    UVStatus _status{ UVStatus::OK };
    std::shared_ptr<TcpConnection> _connection{};
};

auto startConnect( tire::TcpConnectAwaitable* operation ) -> void;

// ======================================================================================
// ==================== TcpConnectAwaitable =============================================
// ======================================================================================

export struct TcpConnectAwaitable final : AwaitableState<TcpConnectResult> {
    TcpConnectAwaitable( Scheduler* scheduler, std::string host, uint16_t port )
        : _scheduler{ scheduler }
        , _host{ std::move( host ) }
        , _port{ port } {
        //
    }

    TcpConnectAwaitable( const TcpConnectAwaitable& other ) = delete;
    TcpConnectAwaitable( TcpConnectAwaitable&& other ) = delete;

    auto operator=( const TcpConnectAwaitable& other ) -> TcpConnectAwaitable& = delete;
    auto operator=( TcpConnectAwaitable&& other ) -> TcpConnectAwaitable& = delete;

    ~TcpConnectAwaitable() = default;

    auto await_ready() noexcept -> bool {
        //
        return false;
    }

    auto await_suspend( std::coroutine_handle<> coroutine ) -> void {
        _coroutine = coroutine;

        _scheduler->schedule( [this]( uv_loop_t* ) -> void {
            //
            startConnect( this );
        } );
    }

    auto await_resume() noexcept -> TcpConnectResult {
        //
        return std::move( _result );
    }

    Scheduler* _scheduler{ nullptr };
    std::shared_ptr<TcpConnection> _connection{};
    std::string _host{};
    uint16_t _port{ 0 };
    uv_connect_t _request{};
};

// Sheduler methods definitions.

auto Scheduler::connect( std::string host, uint16_t port ) -> TcpConnectAwaitable {
    //
    return TcpConnectAwaitable{ this, std::move( host ), port };
}

// Callbacks.

auto completeConnect( TcpConnectAwaitable* operation, UVStatus status ) -> void {
    const auto coroutine = operation->complete( status );
    if ( coroutine ) {
        coroutine.resume();
    }
}

auto failConnect( TcpConnectAwaitable* operation, UVStatus status ) -> void {
    if ( operation->_connection != nullptr ) {
        operation->_scheduler->close( operation->_connection );
        operation->_connection.reset();
    }
    operation->_result._connection.reset();
    completeConnect( operation, status );
}

auto connectCallback( uv_connect_t* request, int status ) -> void {
    auto* operation = static_cast<TcpConnectAwaitable*>( request->data );
    request->data = nullptr;

    const auto connectStatus = static_cast<UVStatus>( status );
    if ( connectStatus != UVStatus::OK ) {
        failConnect( operation, connectStatus );
        return;
    }

    operation->_result._connection = std::move( operation->_connection );
    completeConnect( operation, connectStatus );
}

auto startConnect( TcpConnectAwaitable* operation ) -> void {
    const auto created = TcpConnection::create( operation->_scheduler );
    if ( !created ) {
        failConnect( operation, created.error() );
        return;
    }

    operation->_connection = created.value();

    auto status = UVStatus{ UVStatus::OK };
    sockaddr_in address{};
    status = static_cast<UVStatus>( uv_ip4_addr( operation->_host.c_str(), static_cast<int>( operation->_port ), &address ) );

    if ( status != UVStatus::OK ) {
        failConnect( operation, status );
        return;
    }

    operation->_request.data = operation;
    status = static_cast<UVStatus>( uv_tcp_connect( &operation->_request, operation->_connection->nativeHandle(),
                                                   reinterpret_cast<const sockaddr*>( &address ), connectCallback ) );
    if ( status != UVStatus::OK ) {
        operation->_request.data = nullptr;
        failConnect( operation, status );
    }
}

}  // namespace tire
