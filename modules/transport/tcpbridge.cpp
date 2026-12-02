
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

#include <uv.h>

export module transport : tcpbridge;

import io;

import : tcpframe;

namespace tire {

// {attempts, delay}
constexpr auto d_tcpBridgeRetryOptions = std::pair<size_t, uint64_t>{ 16, 100 };

// ======================================================================================
// ==================== TcpBridgeMessage ================================================
// ======================================================================================

export struct TcpBridgeMessage {
    int _status{ 0 };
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
    auto listen( std::string host, uint16_t port ) -> Task<int>;

    // Accept the next incoming TCP connection on the listener created by listen,
    // replacing the previous client; requires a prior listen call.
    auto accept() -> Task<int>;

    // Connect to a TCP endpoint, retrying with the fixed {16 attempts, 100 ms} options.
    auto connect( std::string host, uint16_t port ) -> Task<int>;

    // Read one framed message.
    auto read() -> Task<TcpBridgeMessage>;

    // Send one framed message.
    auto send( std::vector<std::byte> message ) -> Task<int>;

    // Waits for the given delay in milliseconds on the scheduler and returns
    // the timer status. Pure passthrough, no session state is touched.
    auto timeout( uint64_t milliseconds ) -> Task<int>;

    // Reject new work and close resources after all session Tasks have completed.
    auto close() -> void;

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

auto TcpBridge::listen( std::string host, uint16_t port ) -> Task<int> {
    auto listenAwaitable = _scheduler->listen( std::move( host ), port );

    auto status = 0;
    {
        std::scoped_lock lock{ _sessionMutex };

        if ( _closing ) {
            status = UV_ECANCELED;
        } else {
            _listener = listenAwaitable.listener();
        }
    }

    if ( status != 0 ) {
        co_return status;
    }

    const auto listenResult = co_await listenAwaitable;

    if ( listenResult._status != 0 ) {
        co_return listenResult._status;
    }

    auto listener = std::shared_ptr<TcpListener>{};
    {
        std::scoped_lock lock{ _sessionMutex };

        if ( !_closing ) {
            listener = _listener;
        }
    }

    if ( listener == nullptr ) {
        co_return UV_ECANCELED;
    }

    const auto acceptResult = co_await _scheduler->accept( listener );

    if ( acceptResult._status != 0 ) {
        co_return acceptResult._status;
    }

    {
        std::scoped_lock lock{ _sessionMutex };

        if ( _closing ) {
            status = UV_ECANCELED;
        } else {
            _connection = acceptResult._connection;
        }
    }

    if ( status != 0 ) {
        _scheduler->close( acceptResult._connection );
        co_return status;
    }

    co_return 0;
}

auto TcpBridge::accept() -> Task<int> {
    auto listener = std::shared_ptr<TcpListener>{};
    auto staleConnection = std::shared_ptr<TcpConnection>{};
    auto status = 0;

    {
        std::scoped_lock lock{ _sessionMutex };

        if ( _closing ) {
            status = UV_ECANCELED;
        } else {
            listener = _listener;
            staleConnection = std::move( _connection );

            // A previous client that died mid-frame must not corrupt the next
            // client's stream: drop the partial frame buffer and queued messages.
            _codec.reset();
            _pendingMessages.clear();
        }
    }

    if ( status != 0 ) {
        co_return status;
    }

    if ( staleConnection != nullptr ) {
        _scheduler->close( staleConnection );
    }

    if ( listener == nullptr ) {
        co_return UV_ENOTCONN;
    }

    const auto acceptResult = co_await _scheduler->accept( listener );

    if ( acceptResult._status != 0 ) {
        co_return acceptResult._status;
    }

    {
        std::scoped_lock lock{ _sessionMutex };

        if ( _closing ) {
            status = UV_ECANCELED;
        } else {
            _connection = acceptResult._connection;
        }
    }

    if ( status != 0 ) {
        _scheduler->close( acceptResult._connection );
        co_return status;
    }

    co_return 0;
}

auto TcpBridge::connect( std::string host, uint16_t port ) -> Task<int> {
    auto lastStatus = static_cast<int>( UV_ECANCELED );

    for ( size_t attempt = 0; attempt < d_tcpBridgeRetryOptions.first; ++attempt ) {
        {
            std::scoped_lock lock{ _sessionMutex };

            if ( _closing ) {
                lastStatus = UV_ECANCELED;
                break;
            }
        }

        const auto connectResult = co_await _scheduler->connect( host, port );

        lastStatus = connectResult._status;

        if ( lastStatus == 0 ) {
            {
                std::scoped_lock lock{ _sessionMutex };

                if ( _closing ) {
                    lastStatus = UV_ECANCELED;
                } else {
                    _connection = connectResult._connection;
                }
            }

            if ( lastStatus != 0 ) {
                _scheduler->close( connectResult._connection );
            }

            co_return lastStatus;
        }

        if ( lastStatus == UV_ECANCELED || _closing ) {
            break;
        }

        if ( attempt + 1 < d_tcpBridgeRetryOptions.first ) {
            {
                std::scoped_lock lock{ _sessionMutex };

                if ( _closing ) {
                    lastStatus = UV_ECANCELED;
                    break;
                }
            }

            const auto timerStatus = co_await _scheduler->timeout( d_tcpBridgeRetryOptions.second );

            if ( timerStatus != 0 ) {
                lastStatus = timerStatus;
                break;
            }
        }
    }

    co_return lastStatus;
}

auto TcpBridge::read() -> Task<TcpBridgeMessage> {
    enum class ReadState { CHECK_SESSION, AWAITING_DATA, HANDLING_READ_RESULT, DECODING, COMPLETE };

    auto state{ ReadState::CHECK_SESSION };
    auto connection = std::shared_ptr<TcpConnection>{};
    auto readResult = TcpReadResult{};
    auto result = TcpBridgeMessage{};

    while ( state != ReadState::COMPLETE ) {
        switch ( state ) {
            case ReadState::CHECK_SESSION: {
                {
                    std::scoped_lock lock{ _sessionMutex };

                    if ( !_pendingMessages.empty() ) {
                        result._payload = std::move( _pendingMessages.front() );
                        _pendingMessages.pop_front();
                        state = ReadState::COMPLETE;
                    } else if ( _closing ) {
                        result._status = UV_ECANCELED;
                        state = ReadState::COMPLETE;
                    } else {
                        connection = _connection;
                        state = ReadState::AWAITING_DATA;
                    }
                }

                if ( state == ReadState::AWAITING_DATA && connection == nullptr ) {
                    result._status = UV_ENOTCONN;
                    state = ReadState::COMPLETE;
                }
                break;
            }
            case ReadState::AWAITING_DATA: {
                readResult = co_await _scheduler->read( connection );
                state = ReadState::HANDLING_READ_RESULT;
                break;
            }
            case ReadState::HANDLING_READ_RESULT: {
                if ( readResult._status == 0 ) {
                    state = ReadState::DECODING;
                } else if ( readResult._status != UV_EOF ) {
                    result._status = readResult._status;
                    state = ReadState::COMPLETE;
                } else {
                    result._status = UV_EOF;
                    {
                        std::scoped_lock lock{ _sessionMutex };

                        if ( _codec.endOfStream() == FrameStatus::PARTIAL_EOF ) {
                            result._status = UV_EPROTO;
                        }
                    }
                    state = ReadState::COMPLETE;
                }
                break;
            }
            case ReadState::DECODING: {
                {
                    std::scoped_lock lock{ _sessionMutex };

                    const auto decoded = _codec.push( readResult._bytes );

                    if ( decoded._status == FrameStatus::OVERSIZED ) {
                        result._status = UV_EPROTO;
                        state = ReadState::COMPLETE;
                    } else {
                        for ( auto& decodedMessage : decoded._messages ) {
                            _pendingMessages.push_back( std::move( decodedMessage ) );
                        }

                        if ( !_pendingMessages.empty() ) {
                            result._payload = std::move( _pendingMessages.front() );
                            _pendingMessages.pop_front();
                            state = ReadState::COMPLETE;
                        } else {
                            state = ReadState::CHECK_SESSION;
                        }
                    }
                }
                break;
            }
            case ReadState::COMPLETE: {
                break;
            }
        }
    }

    co_return std::move( result );
}

auto TcpBridge::send( std::vector<std::byte> message ) -> Task<int> {
    auto connection = std::shared_ptr<TcpConnection>{};
    auto status = 0;

    {
        std::scoped_lock lock{ _sessionMutex };

        if ( _closing ) {
            status = UV_ECANCELED;
        } else {
            connection = _connection;
        }
    }

    if ( status != 0 ) {
        co_return status;
    }

    if ( connection == nullptr ) {
        co_return UV_ENOTCONN;
    }

    if ( message.size() > _maximumPayload || message.size() > std::numeric_limits<uint32_t>::max() ) {
        co_return UV_EMSGSIZE;
    }

    auto framed = TcpFrameCodec::encode( message );
    const auto writeResult = co_await _scheduler->write( connection, std::move( framed ) );

    co_return writeResult._status;
}

auto TcpBridge::timeout( uint64_t milliseconds ) -> Task<int> {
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

}  // namespace tire
