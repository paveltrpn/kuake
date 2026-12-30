
module;

#include <atomic>
#include <cstdint>
#include <coroutine>
#include <cstddef>
#include <deque>
#include <limits>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

export module transport : tcpbridge;

import io;

import : tcpframe;

namespace tire {

// {attempts, delay}
constexpr auto d_tcpBridgeRetryOptions = std::pair<size_t, uint64_t>{ 16, 100 };

enum class TcpBridgeReadState {
    //
    CHECK_SESSION,
    AWAITING_DATA,
    HANDLING_READ_RESULT,
    DECODING,
    COMPLETE
};

// ======================================================================================
// ==================== TcpBridgeMessage ================================================
// ======================================================================================

export struct TcpBridgeMessage {
    UVStatus _status{ UVStatus::OK };
    std::vector<std::byte> _payload{};
};

// ======================================================================================
// ==================== TcpBridge =======================================================
// ======================================================================================

export struct TcpBridge final {
    explicit TcpBridge( size_t maximumPayload = TcpFrameCodec::_defaultMaximumPayload )
        : _scheduler{ Scheduler::ptr() }
        , _maximumPayload{ maximumPayload } {
        //
    }

    ~TcpBridge() {
        //
        close();
    }

    TcpBridge( const TcpBridge& ) = delete;
    TcpBridge( TcpBridge&& ) = delete;
    auto operator=( const TcpBridge& ) -> TcpBridge& = delete;
    auto operator=( TcpBridge&& ) -> TcpBridge& = delete;

    // Bind the endpoint, start listening, and accept the first incoming TCP
    // connection. Call once at session startup.
    auto listen( std::string host, uint16_t port ) -> Task<UVStatus>;

    // Accept the next incoming TCP connection on the listener created by listen,
    // replacing the previous client; requires a prior listen call.
    auto accept() -> Task<UVStatus>;

    // Connect to a TCP endpoint, retrying with the fixed {16 attempts, 100 ms} options.
    auto connect( std::string host, uint16_t port ) -> Task<UVStatus>;

    // Read one framed message.
    auto read() -> Task<TcpBridgeMessage>;

    // Send one framed message.
    auto send( std::vector<std::byte> message ) -> Task<UVStatus>;

    // Waits for the given delay in milliseconds on the scheduler and returns
    // the timer status. Pure passthrough, no session state is touched.
    auto timeout( uint64_t milliseconds ) -> Task<UVStatus>;

    // Reject new work and close resources after all session Tasks have completed.
    auto close() -> void;

    auto reset() -> void;

private:
    Scheduler* _scheduler{};

    std::atomic<bool> _closing{ false };
    size_t _maximumPayload{ TcpFrameCodec::_defaultMaximumPayload };
    TcpFrameCodec _codec{ _maximumPayload };

    // Protects session state shared by scheduler coroutines and external threads, including
    // connection handles, codec state, and queued messages.
    std::mutex _sessionMutex{};

    std::shared_ptr<TcpListener> _listener{};
    std::shared_ptr<TcpConnection> _connection{};

    // Messages decoded ahead of the last co_awaited read.
    std::deque<std::vector<std::byte>> _pendingMessages{};
};

auto TcpBridge::listen( std::string host, uint16_t port ) -> Task<UVStatus> {
    auto listenAwaitable = _scheduler->listen( std::move( host ), port );

    auto status = UVStatus{ UVStatus::OK };
    {
        std::scoped_lock lock{ _sessionMutex };

        if ( _closing ) {
            status = UVStatus::ERROR_CANCELED;
        }
    }

    if ( status != UVStatus::OK ) {
        co_return status;
    }

    const auto listenResult = co_await listenAwaitable;

    if ( listenResult._status != UVStatus::OK ) {
        co_return listenResult._status;
    }

    auto listener = listenAwaitable.listener();
    {
        std::scoped_lock lock{ _sessionMutex };

        if ( _closing ) {
            status = UVStatus::ERROR_CANCELED;
        } else {
            _listener = listener;
        }
    }

    if ( status != UVStatus::OK ) {
        _scheduler->close( listener );
        co_return status;
    }

    const auto acceptResult = co_await _scheduler->accept( listener );

    if ( acceptResult._status != UVStatus::OK ) {
        co_return acceptResult._status;
    }

    {
        std::scoped_lock lock{ _sessionMutex };

        if ( _closing ) {
            status = UVStatus::ERROR_CANCELED;
        } else {
            _connection = acceptResult._connection;
        }
    }

    if ( status != UVStatus::OK ) {
        _scheduler->close( acceptResult._connection );
        co_return status;
    }

    co_return UVStatus::OK;
}

auto TcpBridge::accept() -> Task<UVStatus> {
    auto listener = std::shared_ptr<TcpListener>{};
    auto staleConnection = std::shared_ptr<TcpConnection>{};
    auto status = UVStatus{ UVStatus::OK };

    {
        std::scoped_lock lock{ _sessionMutex };

        if ( _closing ) {
            status = UVStatus::ERROR_CANCELED;
        } else {
            listener = _listener;
            staleConnection = std::move( _connection );

            // A previous client that died mid-frame must not corrupt the next
            // client's stream: drop the partial frame buffer and queued messages.
            _codec.reset();
            _pendingMessages.clear();
        }
    }

    if ( status != UVStatus::OK ) {
        co_return status;
    }

    if ( staleConnection != nullptr ) {
        _scheduler->close( staleConnection );
    }

    if ( listener == nullptr ) {
        co_return UVStatus::ERROR_NOT_CONNECTED;
    }

    const auto acceptResult = co_await _scheduler->accept( listener );

    if ( acceptResult._status != UVStatus::OK ) {
        co_return acceptResult._status;
    }

    {
        std::scoped_lock lock{ _sessionMutex };

        if ( _closing ) {
            status = UVStatus::ERROR_CANCELED;
        } else {
            _connection = acceptResult._connection;
        }
    }

    if ( status != UVStatus::OK ) {
        _scheduler->close( acceptResult._connection );
        co_return status;
    }

    co_return UVStatus::OK;
}

auto TcpBridge::connect( std::string host, uint16_t port ) -> Task<UVStatus> {
    auto lastStatus = UVStatus{ UVStatus::ERROR_CANCELED };

    for ( size_t attempt = 0; attempt < d_tcpBridgeRetryOptions.first; ++attempt ) {
        {
            std::scoped_lock lock{ _sessionMutex };

            if ( _closing ) {
                lastStatus = UVStatus::ERROR_CANCELED;
                break;
            }
        }

        const auto connectResult = co_await _scheduler->connect( host, port );

        lastStatus = connectResult._status;

        if ( lastStatus == UVStatus::OK ) {
            {
                std::scoped_lock lock{ _sessionMutex };

                if ( _closing ) {
                    lastStatus = UVStatus::ERROR_CANCELED;
                } else {
                    _connection = connectResult._connection;
                }
            }

            if ( lastStatus != UVStatus::OK ) {
                _scheduler->close( connectResult._connection );
            }

            co_return lastStatus;
        }

        if ( lastStatus == UVStatus::ERROR_CANCELED || _closing ) {
            break;
        }

        if ( attempt + 1 < d_tcpBridgeRetryOptions.first ) {
            {
                std::scoped_lock lock{ _sessionMutex };

                if ( _closing ) {
                    lastStatus = UVStatus::ERROR_CANCELED;
                    break;
                }
            }

            const auto timerStatus = co_await _scheduler->timeout( d_tcpBridgeRetryOptions.second );

            if ( timerStatus != UVStatus::OK ) {
                lastStatus = timerStatus;
                break;
            }
        }
    }

    co_return lastStatus;
}

auto TcpBridge::read() -> Task<TcpBridgeMessage> {
    auto state{ TcpBridgeReadState::CHECK_SESSION };
    auto connection = std::shared_ptr<TcpConnection>{};
    auto readResult = TcpReadResult{};
    auto result = TcpBridgeMessage{};

    while ( state != TcpBridgeReadState::COMPLETE ) {
        switch ( state ) {
            case TcpBridgeReadState::CHECK_SESSION: {
                {
                    std::scoped_lock lock{ _sessionMutex };

                    if ( !_pendingMessages.empty() ) {
                        result._payload = std::move( _pendingMessages.front() );
                        _pendingMessages.pop_front();
                        state = TcpBridgeReadState::COMPLETE;
                    } else if ( _closing ) {
                        result._status = UVStatus::ERROR_CANCELED;
                        state = TcpBridgeReadState::COMPLETE;
                    } else {
                        connection = _connection;
                        state = TcpBridgeReadState::AWAITING_DATA;
                    }
                }

                if ( state == TcpBridgeReadState::AWAITING_DATA && connection == nullptr ) {
                    result._status = UVStatus::ERROR_NOT_CONNECTED;
                    state = TcpBridgeReadState::COMPLETE;
                }
                break;
            }

            case TcpBridgeReadState::AWAITING_DATA: {
                readResult = co_await _scheduler->read( connection );
                state = TcpBridgeReadState::HANDLING_READ_RESULT;
                break;
            }

            case TcpBridgeReadState::HANDLING_READ_RESULT: {
                if ( readResult._status == UVStatus::OK ) {
                    state = TcpBridgeReadState::DECODING;
                } else if ( readResult._status != UVStatus::END_OF_FILE ) {
                    result._status = readResult._status;
                    state = TcpBridgeReadState::COMPLETE;
                } else {
                    result._status = UVStatus::END_OF_FILE;
                    {
                        std::scoped_lock lock{ _sessionMutex };

                        if ( _codec.endOfStream() == FrameStatus::PARTIAL_EOF ) {
                            result._status = UVStatus::ERROR_PROTOCOL;
                        }
                    }
                    state = TcpBridgeReadState::COMPLETE;
                }
                break;
            }

            case TcpBridgeReadState::DECODING: {
                {
                    std::scoped_lock lock{ _sessionMutex };

                    const auto decoded = _codec.push( readResult._bytes );

                    if ( decoded._status == FrameStatus::OVERSIZED ) {
                        result._status = UVStatus::ERROR_PROTOCOL;
                        state = TcpBridgeReadState::COMPLETE;
                    } else {
                        for ( auto& decodedMessage : decoded._messages ) {
                            _pendingMessages.push_back( std::move( decodedMessage ) );
                        }

                        if ( !_pendingMessages.empty() ) {
                            result._payload = std::move( _pendingMessages.front() );
                            _pendingMessages.pop_front();
                            state = TcpBridgeReadState::COMPLETE;
                        } else {
                            state = TcpBridgeReadState::CHECK_SESSION;
                        }
                    }
                }
                break;
            }

            case TcpBridgeReadState::COMPLETE: {
                break;
            }
        }
    }

    co_return std::move( result );
}

auto TcpBridge::send( std::vector<std::byte> message ) -> Task<UVStatus> {
    auto connection = std::shared_ptr<TcpConnection>{};
    auto status = UVStatus{ UVStatus::OK };

    {
        std::scoped_lock lock{ _sessionMutex };

        if ( _closing ) {
            status = UVStatus::ERROR_CANCELED;
        } else {
            connection = _connection;
        }
    }

    if ( status != UVStatus::OK ) {
        co_return status;
    }

    if ( connection == nullptr ) {
        co_return UVStatus::ERROR_NOT_CONNECTED;
    }

    if ( message.size() > _maximumPayload || message.size() > std::numeric_limits<uint32_t>::max() ) {
        co_return UVStatus::ERROR_MESSAGE_SIZE;
    }

    auto framed = TcpFrameCodec::encode( message );
    const auto writeResult = co_await _scheduler->write( connection, std::move( framed ) );

    co_return writeResult._status;
}

auto TcpBridge::timeout( uint64_t milliseconds ) -> Task<UVStatus> {
    co_return co_await _scheduler->timeout( milliseconds );
}

auto TcpBridge::close() -> void {
    _closing = true;

    auto listener = std::shared_ptr<TcpListener>{};
    auto connection = std::shared_ptr<TcpConnection>{};

    {
        std::scoped_lock lock{ _sessionMutex };

        listener = _listener;
        connection = _connection;
    }

    if ( listener != nullptr ) {
        _scheduler->close( listener );
    }

    if ( connection != nullptr ) {
        _scheduler->close( connection );
    }
}

auto TcpBridge::reset() -> void {
    std::scoped_lock lock{ _sessionMutex };

    _listener.reset();
    _connection.reset();
    _codec.reset();
    _pendingMessages.clear();
    _closing = false;
}

}  // namespace tire
