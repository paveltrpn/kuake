
module;

#include <coroutine>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#include <uv.h>

export module io : tcpconnection;

import : awaitablestate;
import : scheduler;

namespace tire {

export struct TcpReadAwaitable;
export struct TcpWriteAwaitable;

export struct TcpReadResult {
    int _status{ 0 };
    std::vector<std::byte> _bytes{};
};

export struct TcpWriteResult {
    int _status{ 0 };
};

// ======================================================================================
// ==================== TcpConnection ===================================================
// ======================================================================================

export struct TcpConnection final {
    TcpConnection() = default;

    TcpConnection( const TcpConnection& other ) = delete;
    TcpConnection( TcpConnection&& other ) = delete;

    auto operator=( const TcpConnection& other ) -> TcpConnection& = delete;
    auto operator=( TcpConnection&& other ) -> TcpConnection& = delete;

    ~TcpConnection() = default;

    [[nodiscard]]
    auto nativeHandle() const -> uv_tcp_t* {
        //
        return const_cast<uv_tcp_t*>( &_handle );
    }

    // Create a connection with an eagerly initialized uv handle.
    static auto create( Scheduler* scheduler ) -> std::expected<std::shared_ptr<TcpConnection>, int> {
        auto connection = std::make_shared<TcpConnection>();
        connection->_scheduler = scheduler;

        const auto status = uv_tcp_init( scheduler->loop(), &connection->_handle );
        if ( status != 0 ) {
            return std::unexpected{ status };
        }

        connection->_initialized = true;
        connection->_lifetime = new std::shared_ptr<TcpConnection>{ connection };
        connection->_handle.data = connection->_lifetime;

        return connection;
    }

    Scheduler* _scheduler{ nullptr };
    uv_tcp_t _handle{};
    std::shared_ptr<TcpConnection>* _lifetime{ nullptr };
    TcpReadAwaitable* _readOperation{ nullptr };
    TcpWriteAwaitable* _writeOperation{ nullptr };
    bool _initialized{ false };
    bool _closing{ false };
};

auto closeConnection( const std::shared_ptr<TcpConnection>& connection ) -> void;
auto startRead( TcpReadAwaitable* operation ) -> void;
auto startWrite( TcpWriteAwaitable* operation ) -> void;

// ======================================================================================
// ==================== TcpReadAwaitable ================================================
// ======================================================================================

export struct TcpReadAwaitable final : AwaitableState<TcpReadResult> {
    explicit TcpReadAwaitable( std::shared_ptr<TcpConnection> connection )
        : _connection{ std::move( connection ) } {
        //
    }

    TcpReadAwaitable( const TcpReadAwaitable& other ) = delete;
    TcpReadAwaitable( TcpReadAwaitable&& other ) = delete;

    auto operator=( const TcpReadAwaitable& other ) -> TcpReadAwaitable& = delete;
    auto operator=( TcpReadAwaitable&& other ) -> TcpReadAwaitable& = delete;

    ~TcpReadAwaitable() = default;

    auto await_ready() noexcept -> bool {
        //
        return false;
    }

    auto await_suspend( std::coroutine_handle<> coroutine ) -> void {
        _coroutine = coroutine;

        _connection->_scheduler->schedule( [this]( uv_loop_t* ) -> void {
            //
            startRead( this );
        } );
    }

    auto await_resume() noexcept -> TcpReadResult {
        //
        return std::move( _result );
    }

    std::shared_ptr<TcpConnection> _connection{};
    void* _allocation{ nullptr };
};

// ======================================================================================
// ==================== TcpWriteAwaitable ===============================================
// ======================================================================================

export struct TcpWriteAwaitable final : AwaitableState<TcpWriteResult> {
    TcpWriteAwaitable( std::shared_ptr<TcpConnection> connection, std::vector<std::byte> bytes )
        : _connection{ std::move( connection ) }
        , _bytes{ std::move( bytes ) } {
        //
    }

    TcpWriteAwaitable( const TcpWriteAwaitable& other ) = delete;
    TcpWriteAwaitable( TcpWriteAwaitable&& other ) = delete;

    auto operator=( const TcpWriteAwaitable& other ) -> TcpWriteAwaitable& = delete;
    auto operator=( TcpWriteAwaitable&& other ) -> TcpWriteAwaitable& = delete;

    ~TcpWriteAwaitable() = default;

    auto await_ready() noexcept -> bool {
        //
        return false;
    }

    auto await_suspend( std::coroutine_handle<> coroutine ) -> void {
        _coroutine = coroutine;

        _connection->_scheduler->schedule( [this]( uv_loop_t* ) -> void {
            //
            startWrite( this );
        } );
    }

    auto await_resume() noexcept -> TcpWriteResult {
        //
        return _result;
    }

    std::shared_ptr<TcpConnection> _connection{};
    std::vector<std::byte> _bytes{};
    uv_write_t _request{};
};

// Sheduler methods definitions.

auto Scheduler::read( const std::shared_ptr<TcpConnection>& connection ) -> TcpReadAwaitable {
    //
    return TcpReadAwaitable{ connection };
}

auto Scheduler::write( const std::shared_ptr<TcpConnection>& connection, std::vector<std::byte> bytes )
    -> TcpWriteAwaitable {
    //
    return TcpWriteAwaitable{ connection, std::move( bytes ) };
}

auto Scheduler::close( const std::shared_ptr<TcpConnection>& connection ) -> void {
    connection->_scheduler->schedule( [connection]( uv_loop_t* ) -> void {
        //
        closeConnection( connection );
    } );
}

// Callbacks.

auto completeRead( TcpReadAwaitable* operation, int status ) -> void {
    if ( operation == nullptr ) {
        return;
    }

    if ( operation->_allocation != nullptr ) {
        std::free( operation->_allocation );
        operation->_allocation = nullptr;
    }

    if ( operation->_connection->_readOperation == operation ) {
        operation->_connection->_readOperation = nullptr;
    }

    const auto coroutine = operation->complete( status );
    if ( coroutine ) {
        coroutine.resume();
    }
}

auto completeWrite( TcpWriteAwaitable* operation, int status ) -> void {
    if ( operation == nullptr ) {
        return;
    }

    if ( operation->_connection->_writeOperation == operation ) {
        operation->_connection->_writeOperation = nullptr;
    }

    const auto coroutine = operation->complete( status );
    if ( coroutine ) {
        coroutine.resume();
    }
}

auto closeConnection( const std::shared_ptr<TcpConnection>& connection ) -> void {
    if ( connection == nullptr || connection->_closing ) {
        return;
    }

    connection->_closing = true;

    auto* readOperation = std::exchange( connection->_readOperation, nullptr );
    connection->_writeOperation = nullptr;

    if ( connection->_initialized && !uv_is_closing( reinterpret_cast<uv_handle_t*>( &connection->_handle ) ) ) {
        uv_read_stop( reinterpret_cast<uv_stream_t*>( &connection->_handle ) );
        uv_close( reinterpret_cast<uv_handle_t*>( &connection->_handle ), []( uv_handle_t* handle ) -> void {
            auto* lifetime = static_cast<std::shared_ptr<TcpConnection>*>( handle->data );
            auto connection = *lifetime;
            delete lifetime;
            handle->data = nullptr;
            connection->_initialized = false;
        } );
    }

    completeRead( readOperation, UV_ECANCELED );
}

auto allocateReadBuffer( uv_handle_t* handle, size_t suggestedSize, uv_buf_t* buffer ) -> void {
    auto* lifetime = static_cast<std::shared_ptr<TcpConnection>*>( handle->data );
    auto connection = *lifetime;
    auto* operation = connection->_readOperation;

    buffer->base = nullptr;
    buffer->len = 0;

    if ( operation == nullptr || operation->_completed || suggestedSize == 0 ) {
        return;
    }

    buffer->base = static_cast<char*>( std::malloc( suggestedSize ) );
    if ( buffer->base == nullptr ) {
        return;
    }

    buffer->len = suggestedSize;
    operation->_allocation = buffer->base;
}

auto readCallback( uv_stream_t* stream, ssize_t nread, const uv_buf_t* buffer ) -> void {
    auto* lifetime = static_cast<std::shared_ptr<TcpConnection>*>( stream->data );
    auto connection = *lifetime;
    auto* operation = connection->_readOperation;

    if ( nread > 0 && operation != nullptr && !operation->_completed && buffer != nullptr && buffer->base != nullptr ) {
        const auto size = static_cast<size_t>( nread );
        operation->_result._bytes.resize( size );
        std::memcpy( operation->_result._bytes.data(), buffer->base, size );
    }

    if ( buffer != nullptr && buffer->base != nullptr ) {
        std::free( buffer->base );
    }

    if ( operation != nullptr ) {
        operation->_allocation = nullptr;
    }

    if ( nread == 0 || operation == nullptr || operation->_completed ) {
        return;
    }

    auto status = 0;
    if ( nread < 0 ) {
        operation->_result._bytes.clear();
        status = static_cast<int>( nread );
    }

    uv_read_stop( stream );
    completeRead( operation, status );
}

auto writeCallback( uv_write_t* request, int status ) -> void {
    auto* operation = static_cast<TcpWriteAwaitable*>( request->data );
    request->data = nullptr;

    if ( operation->_connection->_closing ) {
        status = UV_ECANCELED;
    }

    completeWrite( operation, status );
}

auto startRead( TcpReadAwaitable* operation ) -> void {
    const auto connection = operation->_connection;

    if ( connection->_closing || !connection->_initialized ) {
        completeRead( operation, UV_ECANCELED );
        return;
    }

    if ( connection->_readOperation != nullptr ) {
        completeRead( operation, UV_EALREADY );
        return;
    }

    connection->_readOperation = operation;
    const auto status =
        uv_read_start( reinterpret_cast<uv_stream_t*>( &connection->_handle ), allocateReadBuffer, readCallback );

    if ( status != 0 ) {
        completeRead( operation, status );
    }
}

auto startWrite( TcpWriteAwaitable* operation ) -> void {
    const auto connection = operation->_connection;

    if ( connection->_closing || !connection->_initialized ) {
        completeWrite( operation, UV_ECANCELED );
        return;
    }
    if ( connection->_writeOperation != nullptr ) {
        completeWrite( operation, UV_EALREADY );
        return;
    }

    if ( operation->_bytes.size() > std::numeric_limits<unsigned int>::max() ) {
        completeWrite( operation, UV_EINVAL );
        return;
    }

    connection->_writeOperation = operation;
    operation->_request.data = operation;
    auto buffer = uv_buf_init( reinterpret_cast<char*>( operation->_bytes.data() ),
                               static_cast<unsigned int>( operation->_bytes.size() ) );
    const auto status = uv_write( &operation->_request, reinterpret_cast<uv_stream_t*>( &connection->_handle ), &buffer,
                                  1, writeCallback );
    if ( status != 0 ) {
        operation->_request.data = nullptr;
        completeWrite( operation, status );
    }
}

}  // namespace tire
