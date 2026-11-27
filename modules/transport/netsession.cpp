module;

#include <atomic>
#include <coroutine>
#include <cstddef>
#include <cstdint>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <uv.h>

export module transport : netsession;

import io;
import common;
import time;
import log;

import : tcpbridge;
import : msgcodec;
import : handshake;
import : keepalive;

namespace tire {

constexpr auto kQueueCapacity = size_t{ 8192 };

constexpr auto kKeepaliveDelayMilliseconds = uint64_t{ 250 };

constexpr auto kWriterPollMilliseconds = uint64_t{ 2 };

export enum class NetSessionStatus {
    //
    IDLE,
    CONNECTING,
    CONNECTED,
    FAILED,
    CLOSED
};

// ======================================================================================
// ==================== NetSession ======================================================
// ======================================================================================

// Synchronous non-blocking session layer on top of TcpBridge for the game
// plane. A uv-thread pump coroutine owns connect with retry, the handshake
// and the eternal reader loop feeding an incoming ring; a writer coroutine
// drains an outgoing ring and keeps the connection alive. The game plane
// only ever touches connect, status, trySend, tryPop and close from any
// thread.
//
// Reader and writer are two separate coroutines because one coroutine cannot
// run two eternal loops: the reader blocks in read() while the writer must
// still fire keepalives, so the writer polls a 2 ms scheduler timeout instead
// of a job or uv_async wakeup primitive.

export struct NetSession final {
    NetSession()
        : _scheduler{ Scheduler::ptr() } {
        //
    }

    ~NetSession() {
        close();

        // Join the uv-thread coroutines by spinning on the done flags:
        // Task<void> has no done query and its frame survives completion.
        // The uv thread must still be alive here, so a NetSession must be
        // destroyed before Scheduler::shutdown() drops all future jobs.
        if ( !_pump.empty() ) {
            while ( !_pumpDone.load() || !_writerDone.load() ) {
                std::this_thread::yield();
            }
        }
    }

    NetSession( const NetSession& ) = delete;
    NetSession( NetSession&& ) = delete;
    auto operator=( const NetSession& ) -> NetSession& = delete;
    auto operator=( NetSession&& ) -> NetSession& = delete;

    // Fire-and-forget connect: the coroutine prologues run on the calling
    // thread until the first suspension, the rest happens on the uv thread.
    // A NetSession is single shot, a second connect is ignored.
    auto connect( std::string host, uint16_t port ) -> void;

    // Current session status.
    auto status() -> NetSessionStatus;

    // Queues a payload copy for the writer coroutine. Returns 0 when queued,
    // UV_EMSGSIZE over the frame codec limit, UV_ECANCELED when closing or
    // closed, the session error when FAILED, UV_ENOTCONN when not connected.
    auto trySend( const std::vector<std::byte>& message ) -> int;

    // Drains one queued incoming payload, then reports the session status.
    // Returns 0 with a payload, UV_EAGAIN when alive and empty (also while
    // connecting), UV_ECANCELED when closed, UV_ENOTCONN when never
    // connected, otherwise the terminal session error.
    auto tryPop() -> TcpBridgeMessage;

    // Rejects new work and closes the bridge; status transitions happen in
    // the coroutines.
    auto close() -> void;

private:
    // Connect, handshake and eternal reader loop, transplanted from the
    // client session state machine.
    auto pump() -> Task<void>;

    // Eternal writer loop: drains the outgoing ring and fires keepalives.
    auto writer() -> Task<void>;

    // CAS to CLOSED from CONNECTING or CONNECTED only, so a writer-side
    // FAILED and its error code are never downgraded by the close path.
    auto tryClose() -> void;

    // Records a terminal session error, then fails the status.
    auto failWith( int status ) -> void;

private:
    // Coroutine handles first: they quiesce before the rings and the bridge
    // they reference are destroyed.
    Task<void> _pump{};
    Task<void> _writer{};

    common::SPSCRingBuffer<std::vector<std::byte>> _incoming{ kQueueCapacity };
    common::SPSCRingBuffer<std::vector<std::byte>> _outgoing{ kQueueCapacity };

    std::atomic<NetSessionStatus> _status{ NetSessionStatus::IDLE };
    std::atomic<int> _sessionError{ 0 };
    std::atomic<bool> _closing{ false };

    // Set as each coroutine's last statement, consumed by the join spin.
    std::atomic<bool> _pumpDone{ false };
    std::atomic<bool> _writerDone{ false };

    Scheduler* _scheduler{};
    TcpBridge _bridge{};
    std::string _host{};
    uint16_t _port{};
    double _lastKeepaliveTime{};  // Writer coroutine only.
};

auto NetSession::connect( std::string host, uint16_t port ) -> void {
    if ( !_pump.empty() ) {
        return;
    }

    _host = std::move( host );
    _port = port;
    _status = NetSessionStatus::CONNECTING;

    _pump = pump();
    _writer = writer();
}

auto NetSession::status() -> NetSessionStatus {
    return _status.load();
}

auto NetSession::trySend( const std::vector<std::byte>& message ) -> int {
    if ( message.size() > TcpFrameCodec::_defaultMaximumPayload ) {
        return UV_EMSGSIZE;
    }

    if ( _closing.load() ) {
        return UV_ECANCELED;
    }

    const auto currentStatus = _status.load();

    if ( currentStatus == NetSessionStatus::FAILED ) {
        return _sessionError.load();
    }

    if ( currentStatus == NetSessionStatus::CLOSED ) {
        return UV_ECANCELED;
    }

    if ( currentStatus != NetSessionStatus::CONNECTED ) {
        return UV_ENOTCONN;
    }

    // A full ring silently evicts the oldest payload, accepted by design.
    _outgoing.push( message );

    return 0;
}

auto NetSession::tryPop() -> TcpBridgeMessage {
    // Drain queued payloads first, then report the status, so the game plane
    // observes every payload that arrived before a terminal error.
    auto message = _incoming.tryPop();

    if ( message ) {
        return TcpBridgeMessage{ 0, std::move( *message ) };
    }

    const auto currentStatus = _status.load();

    if ( currentStatus == NetSessionStatus::FAILED ) {
        return TcpBridgeMessage{ _sessionError.load(), {} };
    }

    if ( currentStatus == NetSessionStatus::CLOSED ) {
        return TcpBridgeMessage{ UV_ECANCELED, {} };
    }

    if ( currentStatus == NetSessionStatus::IDLE ) {
        return TcpBridgeMessage{ UV_ENOTCONN, {} };
    }

    // CONNECTING or CONNECTED with an empty queue: alive, nothing to read.
    return TcpBridgeMessage{ UV_EAGAIN, {} };
}

auto NetSession::close() -> void {
    _closing.exchange( true );
    _bridge.close();
}

auto NetSession::tryClose() -> void {
    auto expected = NetSessionStatus::CONNECTING;

    if ( !_status.compare_exchange_strong( expected, NetSessionStatus::CLOSED ) ) {
        expected = NetSessionStatus::CONNECTED;
        _status.compare_exchange_strong( expected, NetSessionStatus::CLOSED );
    }
}

auto NetSession::failWith( int status ) -> void {
    _sessionError = status;
    _status = NetSessionStatus::FAILED;
}

auto NetSession::pump() -> Task<void> {
    enum class PumpState { CONNECTING, SENDING_HANDSHAKE, RECEIVING_HANDSHAKE, READING, COMPLETE };

    auto state{ PumpState::CONNECTING };

    while ( state != PumpState::COMPLETE ) {
        switch ( state ) {
            case PumpState::CONNECTING: {
                const auto connectStatus =
                    co_await _bridge.connect( _host, _port, TcpBridgeRetryOptions{} );

                if ( connectStatus == UV_ECANCELED ) {
                    tryClose();
                    state = PumpState::COMPLETE;
                } else if ( connectStatus != 0 ) {
                    failWith( connectStatus );
                    state = PumpState::COMPLETE;
                } else {
                    log::info( "netsession: connected to {}:{}", _host, _port );
                    state = PumpState::SENDING_HANDSHAKE;
                }
                break;
            }

            case PumpState::SENDING_HANDSHAKE: {
                const auto sendStatus = co_await _bridge.send( handshakeRequestPayload() );

                if ( sendStatus == UV_ECANCELED ) {
                    tryClose();
                    state = PumpState::COMPLETE;
                } else if ( sendStatus != 0 ) {
                    failWith( sendStatus );
                    state = PumpState::COMPLETE;
                } else {
                    state = PumpState::RECEIVING_HANDSHAKE;
                }
                break;
            }

            case PumpState::RECEIVING_HANDSHAKE: {
                const auto message = co_await _bridge.read();

                if ( message._status == UV_ECANCELED ) {
                    tryClose();
                    state = PumpState::COMPLETE;
                } else if ( message._status != 0 ) {
                    failWith( message._status );
                    state = PumpState::COMPLETE;
                } else {
                    const auto reply = parseHandshakeReply( message._payload );

                    if ( !reply ) {
                        failWith( UV_EPROTO );
                        state = PumpState::COMPLETE;
                    } else if ( reply->_type == HandshakeReply::REJECT ) {
                        log::warning( "netsession: handshake rejected: {}", reply->_reason );
                        failWith( UV_ECONNREFUSED );
                        state = PumpState::COMPLETE;
                    } else {
                        log::info( "netsession: handshake accepted" );
                        _status = NetSessionStatus::CONNECTED;
                        state = PumpState::READING;
                    }
                }
                break;
            }

            case PumpState::READING: {
                while ( true ) {
                    auto message = co_await _bridge.read();

                    if ( message._status == UV_ECANCELED ) {
                        tryClose();
                        state = PumpState::COMPLETE;
                        break;
                    }

                    if ( message._status != 0 ) {
                        failWith( message._status );
                        state = PumpState::COMPLETE;
                        break;
                    }

                    if ( !message._payload.empty() ) {
                        const auto first = std::to_integer<uint8_t>( message._payload.front() );
                        const auto type = static_cast<GameMsgType>( first );

                        if ( type == GameMsgType::KEEPALIVE ) {
                            const auto keepalive = parseKeepalive( message._payload );

                            if ( !keepalive ) {
                                failWith( UV_EPROTO );
                                state = PumpState::COMPLETE;
                                break;
                            }

                            // Keepalive frames are consumed internally.
                            continue;
                        }
                    }

                    _incoming.push( std::move( message._payload ) );
                }
                break;
            }

            case PumpState::COMPLETE: {
                break;
            }
        }
    }

    _pumpDone = true;
}

auto NetSession::writer() -> Task<void> {
    while ( true ) {
        const auto timeoutStatus = co_await _scheduler->timeout( kWriterPollMilliseconds );

        if ( timeoutStatus != 0 ) {
            break;
        }

        if ( _closing.load() ) {
            break;
        }

        const auto currentStatus = _status.load();

        if ( currentStatus == NetSessionStatus::FAILED ||
             currentStatus == NetSessionStatus::CLOSED ) {
            break;
        }

        if ( currentStatus != NetSessionStatus::CONNECTED ) {
            continue;
        }

        // Drain the outgoing ring into the bridge before the keepalive check.
        auto sendStatus = 0;

        while ( sendStatus == 0 ) {
            auto message = _outgoing.tryPop();

            if ( !message ) {
                break;
            }

            sendStatus = co_await _bridge.send( std::move( *message ) );
        }

        if ( sendStatus == 0 ) {
            const auto now = Time::sysDoubleTime();
            const auto keepaliveDue = static_cast<double>( kKeepaliveDelayMilliseconds ) / 1000.0;

            if ( now - _lastKeepaliveTime >= keepaliveDue ) {
                sendStatus = co_await _bridge.send( keepalivePayload( static_cast<float>( now ) ) );

                if ( sendStatus == 0 ) {
                    _lastKeepaliveTime = now;
                }
            }
        }

        if ( sendStatus != 0 && sendStatus != UV_ECANCELED ) {
            _sessionError = sendStatus;
            _status = NetSessionStatus::FAILED;
            _bridge.close();
        }
    }

    _writerDone = true;
}

}  // namespace tire
