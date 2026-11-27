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
import log;

import : tcpbridge;
import : msgcodec;
import : handshake;

namespace tire {

constexpr auto kQueueCapacity = size_t{ 8192 };

constexpr auto kWriterPollMilliseconds = uint64_t{ 2 };

export enum class NetSessionStatus {
    //
    IDLE,
    CONNECTING,
    CONNECTED,
    FAILED,
    CLOSED
};

enum class PumpState {
    //
    CONNECTING,
    ACCEPTING,
    SENDING_HANDSHAKE,
    RECEIVING_HANDSHAKE,
    READING,
    COMPLETE
};

// ======================================================================================
// ==================== NetSession ======================================================
// ======================================================================================

// Synchronous non-blocking session layer on top of TcpBridge for the game
// plane. Two uv-thread pump coroutines own the transport side: the client
// pump connects with retry, handshakes and reads forever into an incoming
// ring, the server pump accepts clients one after another, handshakes each
// one and reads until it leaves; a writer coroutine drains an outgoing ring.
// The game plane only ever touches connect, listen, status, trySend, tryPop
// and close from any thread.
//
// Reader and writer are two separate coroutines because one coroutine cannot
// run two eternal loops: the reader blocks in read() while the game plane
// needs non-blocking trySend and tryPop, so the writer polls a 2 ms scheduler
// timeout instead of a job or uv_async wakeup primitive.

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

    // Fire-and-forget connect: starts the client pump. The coroutine
    // prologues run on the calling thread until the first suspension, the
    // rest happens on the uv thread. A NetSession is single shot, a second
    // connect is ignored.
    auto connect( std::string host, uint16_t port ) -> void;

    // Fire-and-forget listen: starts the server pump. The pump accepts
    // clients one after another on the stored listener and serves each one
    // with the same handshake and ring mechanics. A NetSession is single
    // shot, a second listen is ignored.
    auto listen( std::string host, uint16_t port ) -> void;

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
    // Client pump: connect with retry, handshake and an eternal reader into
    // the incoming ring. Terminal on any transport, handshake or read error.
    auto pumpClient() -> Task<void>;

    // Server pump: accept clients one after another, handshake each one and
    // read until it leaves, then accept the next one. TcpBridge listen
    // already accepts the first client.
    auto pumpServer() -> Task<void>;

    // Shared eternal reader: pushes every payload into the incoming ring and
    // returns the first non-zero read status. The caller owns the error
    // policy, including the canceled close path.
    auto readUntilTerminal() -> Task<int>;

    // Eternal writer loop: drains the outgoing ring into the bridge. A send
    // failing with UV_ENOTCONN is not an error: there is no client between
    // server accepts, and the game plane cannot enqueue while the status is
    // not CONNECTED, so this is insurance for the enqueue-vs-disconnect
    // race.
    auto writer() -> Task<void>;

    // Server pump only: flips the status back to CONNECTING first, so a
    // game-plane trySend during the drain window is rejected with
    // UV_ENOTCONN, then drains the outgoing ring of the departed client.
    // Legal SPSC use: pump and writer both run on the uv thread, so this
    // stays the single consumer. The incoming ring is not drained, its
    // producer cannot pop it, and a stale keepalive of a dead client is
    // harmless.
    auto restartAccept() -> void;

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
};

auto NetSession::connect( std::string host, uint16_t port ) -> void {
    if ( !_pump.empty() ) {
        return;
    }

    _host = std::move( host );
    _port = port;
    _status = NetSessionStatus::CONNECTING;

    _pump = pumpClient();
    _writer = writer();
}

auto NetSession::listen( std::string host, uint16_t port ) -> void {
    if ( !_pump.empty() ) {
        return;
    }

    _host = std::move( host );
    _port = port;
    _status = NetSessionStatus::CONNECTING;

    _pump = pumpServer();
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

auto NetSession::restartAccept() -> void {
    // The status flip first: a game-plane trySend during the drain window
    // then sees CONNECTING and is rejected with UV_ENOTCONN.
    _status = NetSessionStatus::CONNECTING;

    while ( true ) {
        const auto message = _outgoing.tryPop();

        if ( !message ) {
            break;
        }
    }
}

auto NetSession::pumpClient() -> Task<void> {
    auto state{ PumpState::CONNECTING };

    while ( state != PumpState::COMPLETE ) {
        switch ( state ) {
            case PumpState::CONNECTING: {
                const auto transportStatus = co_await _bridge.connect( _host, _port, TcpBridgeRetryOptions{} );

                if ( transportStatus == UV_ECANCELED ) {
                    tryClose();
                    state = PumpState::COMPLETE;
                } else if ( transportStatus != 0 ) {
                    failWith( transportStatus );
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
                const auto readStatus = co_await readUntilTerminal();

                if ( readStatus == UV_ECANCELED ) {
                    tryClose();
                } else {
                    failWith( readStatus );
                }

                state = PumpState::COMPLETE;
                break;
            }

            case PumpState::COMPLETE: {
                break;
            }

            default: {
                break;
            }
        }
    }

    _pumpDone = true;
}

auto NetSession::pumpServer() -> Task<void> {
    auto state{ PumpState::ACCEPTING };
    auto firstClient{ true };

    while ( state != PumpState::COMPLETE ) {
        switch ( state ) {
            case PumpState::ACCEPTING: {
                auto transportStatus = 0;

                if ( firstClient ) {
                    // TcpBridge listen already accepts the first client.
                    firstClient = false;

                    transportStatus = co_await _bridge.listen( _host, _port );

                    if ( transportStatus == 0 ) {
                        log::info( "netsession: listening on {}:{}", _host, _port );
                    }
                } else {
                    transportStatus = co_await _bridge.accept();
                }

                if ( transportStatus == UV_ECANCELED ) {
                    tryClose();
                    state = PumpState::COMPLETE;
                } else if ( transportStatus != 0 ) {
                    failWith( transportStatus );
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
                    if ( message._status == UV_EOF ) {
                        log::info( "netsession: client disconnected" );
                    } else {
                        log::warning( "netsession: client read failed: {}", uv_strerror( message._status ) );
                    }

                    restartAccept();
                    state = PumpState::ACCEPTING;
                } else {
                    const auto request = parseHandshakeRequest( message._payload );

                    if ( !request ) {
                        log::warning( "netsession: unexpected handshake" );

                        restartAccept();
                        state = PumpState::ACCEPTING;
                    } else if ( *request != kHandshakeProtocolVersion ) {
                        const auto sendStatus =
                            co_await _bridge.send( handshakeRejectPayload( kHandshakeVersionMismatchReason ) );

                        if ( sendStatus != 0 ) {
                            log::warning( "netsession: handshake reply send failed: {}", uv_strerror( sendStatus ) );
                        }

                        log::warning( "netsession: rejected client protocol version {}", *request );

                        restartAccept();
                        state = PumpState::ACCEPTING;
                    } else {
                        const auto sendStatus = co_await _bridge.send( handshakeAcceptPayload() );

                        if ( sendStatus != 0 ) {
                            log::warning( "netsession: handshake reply send failed: {}", uv_strerror( sendStatus ) );

                            restartAccept();
                            state = PumpState::ACCEPTING;
                        } else {
                            log::info( "netsession: handshake done" );

                            _status = NetSessionStatus::CONNECTED;
                            state = PumpState::READING;
                        }
                    }
                }
                break;
            }

            case PumpState::READING: {
                const auto readStatus = co_await readUntilTerminal();

                if ( readStatus == UV_ECANCELED ) {
                    tryClose();
                    state = PumpState::COMPLETE;
                } else {
                    if ( readStatus == UV_EOF ) {
                        log::info( "netsession: client disconnected" );
                    } else {
                        log::warning( "netsession: client read failed: {}", uv_strerror( readStatus ) );
                    }

                    restartAccept();
                    state = PumpState::ACCEPTING;
                }
                break;
            }

            case PumpState::COMPLETE: {
                break;
            }

            default: {
                break;
            }
        }
    }

    _pumpDone = true;
}

auto NetSession::readUntilTerminal() -> Task<int> {
    while ( true ) {
        auto message = co_await _bridge.read();

        if ( message._status != 0 ) {
            co_return message._status;
        }

        _incoming.push( std::move( message._payload ) );
    }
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

        if ( currentStatus == NetSessionStatus::FAILED || currentStatus == NetSessionStatus::CLOSED ) {
            break;
        }

        if ( currentStatus != NetSessionStatus::CONNECTED ) {
            continue;
        }

        // Drain the outgoing ring into the bridge.
        auto sendStatus = 0;

        while ( sendStatus == 0 ) {
            auto message = _outgoing.tryPop();

            if ( !message ) {
                break;
            }

            sendStatus = co_await _bridge.send( std::move( *message ) );
        }

        if ( sendStatus != 0 && sendStatus != UV_ECANCELED && sendStatus != UV_ENOTCONN ) {
            _sessionError = sendStatus;
            _status = NetSessionStatus::FAILED;
            _bridge.close();
        }
    }

    _writerDone = true;
}

}  // namespace tire
