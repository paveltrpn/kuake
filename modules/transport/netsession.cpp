module;

#include <atomic>
#include <coroutine>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

export module transport : netsession;

import io;
import common;
import log;

import : tcpbridge;

namespace tire {

constexpr auto d_queueCapacity = size_t{ 8192 };

constexpr auto d_serverWriterPollMS = uint64_t{ 16 };
constexpr auto d_clientWriterPollMS = uint64_t{ 16 };

export enum NetSessionStatus {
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
    READING,
    COMPLETE
};

// ======================================================================================
// ==================== NetSession ======================================================
// ======================================================================================

// Synchronous non-blocking session layer on top of TcpBridge for the game
// plane.
//
// Two uv-thread pump coroutines own the transport side - the client
// pump connects with retry and reads forever into an incoming ring, the
// server pump accepts clients one after another and reads until each one
// leaves; a writer coroutine drains an outgoing ring. CONNECTED means the
// transport is established, the app-level signon belongs to the game
// plane. The game plane only ever touches connect, listen, status, trySend,
// tryPop and close from any thread.
//
// Reader and writer are two separate coroutines because one coroutine cannot
// run two eternal loops. The reader blocks in read() while the game plane
// needs non-blocking trySend and tryPop, so the writer polls a 2 ms scheduler
// timeout instead of a job or uv_async wakeup primitive.

export struct NetSession final {
    NetSession() = default;

    ~NetSession() {
        close();
        waitForCompletion();
    }

    NetSession( const NetSession& ) = delete;
    NetSession( NetSession&& ) = delete;
    auto operator=( const NetSession& ) -> NetSession& = delete;
    auto operator=( NetSession&& ) -> NetSession& = delete;

    // Starts the client pump (fire-and-forget). The coroutine
    // prologues run on the calling thread until the first suspension, the
    // rest happens on the uv thread. A start while already active is ignored;
    // haltClient resets the session for reuse in either role.
    auto startClient( std::string host, uint16_t port ) -> void;
    auto haltClient() -> void;

    // Starts the server pump (fire-and-forget). The pump accepts
    // clients one after another on the stored listener and serves each one
    // with the same ring mechanics. A start while already active is ignored;
    // haltServer resets the session for reuse in either role.
    auto startServer( std::string host, uint16_t port ) -> void;
    auto haltServer() -> void;

    // Current session status.
    auto status() -> NetSessionStatus;

    // Queues a payload copy for the writer coroutine. Returns UVStatus::OK when queued,
    // UVStatus::ERROR_MESSAGE_SIZE over the frame codec limit, UVStatus::ERROR_CANCELED when closing or
    // closed, the session error when FAILED, UVStatus::ERROR_NOT_CONNECTED when not connected.
    auto trySend( std::span<const std::byte> message ) -> UVStatus;

    // Drains one queued incoming payload, then reports the session status.
    // Returns UVStatus::OK with a payload, UVStatus::ERROR_AGAIN when alive and empty (also while
    // connecting), UVStatus::ERROR_CANCELED when closed, UVStatus::ERROR_NOT_CONNECTED when never
    // connected, otherwise the terminal session error.
    auto tryPop() -> TcpBridgeMessage;

    // Rejects new work and closes the bridge; status transitions happen in
    // the coroutines.
    auto close() -> void;

private:
    // Connect with retry and an eternal reader into the
    // incoming ring. Terminal on any transport or read error.
    auto pumpClient() -> Task<void>;

    // Accept clients one after another and read until each one
    // leaves, then accept the next one. TcpBridge listen already accepts the
    // first client.
    auto pumpServer() -> Task<void>;

    // Shared eternal reader.
    //
    // Pushes every payload into the incoming ring and
    // returns the first non-zero read status. The caller owns the error
    // policy, including the canceled close path.
    auto readUntilTerminal() -> Task<UVStatus>;

    // Eternal writer loop.
    //
    // Drains the outgoing ring into the bridge.
    //
    // A send failing with UVStatus::ERROR_NOT_CONNECTED is not an error - there is no client between
    // server accepts, and the game plane cannot enqueue while the status is
    // not CONNECTED, so this is insurance for the enqueue-vs-disconnect
    // race.
    auto writer( uint64_t tickrate ) -> Task<void>;

    // Server pump only.
    //
    // Flips the status back to CONNECTING first, so a
    // game-plane trySend during the drain window is rejected with
    // UVStatus::ERROR_NOT_CONNECTED, then drains the outgoing ring of the departed client.
    // Legal SPSC use: pump and writer both run on the uv thread, so this
    // stays the single consumer. The incoming ring is not drained, its
    // producer cannot pop it, and a stale keepalive of a dead client is
    // harmless.
    auto restartAccept() -> void;

    // CAS to CLOSED from CONNECTING or CONNECTED only, so a writer-side
    // FAILED and its error code are never downgraded by the close path.
    auto tryClose() -> void;

    // Records a terminal session error, then fails the status.
    auto failWith( UVStatus status ) -> void;

    auto waitForCompletion() -> void;
    auto halt() -> void;

private:
    // Coroutine handles first: they quiesce before the rings and the bridge
    // they reference are destroyed.
    Task<void> _pump{};
    Task<void> _writer{};

    common::SPSCRingBuffer<std::vector<std::byte>> _incoming{ d_queueCapacity };
    common::SPSCRingBuffer<std::vector<std::byte>> _outgoing{ d_queueCapacity };

    std::atomic<NetSessionStatus> _status{ NetSessionStatus::IDLE };
    std::atomic<UVStatus> _sessionError{ UVStatus::OK };
    std::atomic<bool> _closing{ false };

    // Set as each coroutine's last statement, consumed by the join spin.
    std::atomic<bool> _pumpDone{ false };
    std::atomic<bool> _writerDone{ false };

    TcpBridge _bridge{};

    std::string _host{};
    uint16_t _port{};
};

auto NetSession::startClient( std::string host, uint16_t port ) -> void {
    if ( !_pump.empty() ) {
        return;
    }

    _host = std::move( host );
    _port = port;
    _status = NetSessionStatus::CONNECTING;

    _pump = pumpClient();
    _writer = writer( d_clientWriterPollMS );
}

auto NetSession::haltClient() -> void {
    halt();
}

auto NetSession::startServer( std::string host, uint16_t port ) -> void {
    if ( !_pump.empty() ) {
        return;
    }

    _host = std::move( host );
    _port = port;
    _status = NetSessionStatus::CONNECTING;

    _pump = pumpServer();
    _writer = writer( d_serverWriterPollMS );
}

auto NetSession::haltServer() -> void {
    halt();
}

auto NetSession::status() -> NetSessionStatus {
    return _status.load();
}

auto NetSession::trySend( std::span<const std::byte> message ) -> UVStatus {
    if ( message.size() > TcpFrameCodec::_defaultMaximumPayload ) {
        return UVStatus::ERROR_MESSAGE_SIZE;
    }

    if ( _closing.load() ) {
        return UVStatus::ERROR_CANCELED;
    }

    const auto currentStatus = _status.load();

    if ( currentStatus == NetSessionStatus::FAILED ) {
        return _sessionError.load();
    }

    if ( currentStatus == NetSessionStatus::CLOSED ) {
        return UVStatus::ERROR_CANCELED;
    }

    if ( currentStatus != NetSessionStatus::CONNECTED ) {
        return UVStatus::ERROR_NOT_CONNECTED;
    }

    // A full ring silently evicts the oldest payload, accepted by design.
    _outgoing.push( std::vector<std::byte>{ message.begin(), message.end() } );

    return UVStatus::OK;
}

auto NetSession::tryPop() -> TcpBridgeMessage {
    // Drain queued payloads first, then report the status, so the game plane
    // observes every payload that arrived before a terminal error.
    auto message = _incoming.tryPop();

    // Alright, obtain some data from queue.
    if ( message ) {
        return TcpBridgeMessage{ UVStatus::OK, std::move( *message ) };
    }

    // Next cases is all about bad date or empty queue.

    const auto currentStatus = _status.load();

    if ( currentStatus == NetSessionStatus::FAILED ) {
        return TcpBridgeMessage{ _sessionError.load(), {} };
    }

    if ( currentStatus == NetSessionStatus::CLOSED ) {
        return TcpBridgeMessage{ UVStatus::ERROR_CANCELED, {} };
    }

    if ( currentStatus == NetSessionStatus::IDLE ) {
        return TcpBridgeMessage{ UVStatus::ERROR_NOT_CONNECTED, {} };
    }

    // CONNECTING or CONNECTED with an empty queue: alive, nothing to read.
    // NOTE: strange logic to signal of empty incoming queue, change it!
    return TcpBridgeMessage{ UVStatus::ERROR_AGAIN, {} };
}

auto NetSession::close() -> void {
    _closing.exchange( true );
    _bridge.close();
}

auto NetSession::waitForCompletion() -> void {
    // Join the uv-thread coroutines by spinning on the done flags.
    // Task<void> has no done query and its frame survives completion.
    // The uv thread must still be alive here, so a NetSession must be
    // destroyed before Scheduler::shutdown() drops all future jobs.
    if ( !_pump.empty() ) {
        while ( !_pumpDone.load() || !_writerDone.load() ) {
            std::this_thread::yield();
        }
    }
}

auto NetSession::halt() -> void {
    close();
    waitForCompletion();

    _pump = Task<void>{};
    _writer = Task<void>{};

    while ( true ) {
        const auto message = _incoming.tryPop();

        if ( !message ) {
            break;
        }
    }

    while ( true ) {
        const auto message = _outgoing.tryPop();

        if ( !message ) {
            break;
        }
    }

    _bridge.reset();
    _host.clear();
    _port = 0;
    _sessionError = UVStatus::OK;
    _pumpDone = false;
    _writerDone = false;
    _closing = false;
    _status = NetSessionStatus::IDLE;
}

auto NetSession::tryClose() -> void {
    auto expected = NetSessionStatus::CONNECTING;

    if ( !_status.compare_exchange_strong( expected, NetSessionStatus::CLOSED ) ) {
        expected = NetSessionStatus::CONNECTED;
        _status.compare_exchange_strong( expected, NetSessionStatus::CLOSED );
    }
}

auto NetSession::failWith( UVStatus status ) -> void {
    _sessionError = status;
    _status = NetSessionStatus::FAILED;
}

auto NetSession::restartAccept() -> void {
    // The status flip first: a game-plane trySend during the drain window
    // then sees CONNECTING and is rejected with UVStatus::ERROR_NOT_CONNECTED.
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
                const auto transportStatus = co_await _bridge.connect( _host, _port );

                if ( transportStatus == UVStatus::ERROR_CANCELED ) {
                    tryClose();
                    state = PumpState::COMPLETE;
                } else if ( transportStatus != UVStatus::OK ) {
                    failWith( transportStatus );
                    state = PumpState::COMPLETE;
                } else {
                    log::info( "netsession: connected to {}:{}", _host, _port );

                    // Transport established only, the app-level signon
                    // belongs to the game plane.
                    _status = NetSessionStatus::CONNECTED;

                    state = PumpState::READING;
                }
                break;
            }

            case PumpState::READING: {
                const auto readStatus = co_await readUntilTerminal();

                if ( readStatus == UVStatus::ERROR_CANCELED ) {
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
                auto transportStatus = UVStatus{ UVStatus::OK };

                if ( firstClient ) {
                    // TcpBridge listen already accepts the first client.
                    firstClient = false;

                    transportStatus = co_await _bridge.listen( _host, _port );

                    if ( transportStatus == UVStatus::OK ) {
                        log::info( "netsession: listening on {}:{}", _host, _port );
                    }
                } else {
                    transportStatus = co_await _bridge.accept();
                }

                if ( transportStatus == UVStatus::ERROR_CANCELED ) {
                    tryClose();
                    state = PumpState::COMPLETE;
                } else if ( transportStatus != UVStatus::OK ) {
                    failWith( transportStatus );
                    state = PumpState::COMPLETE;
                } else {
                    // Transport established only, the app-level signon
                    // belongs to the game plane.
                    _status = NetSessionStatus::CONNECTED;

                    state = PumpState::READING;
                }
                break;
            }

            case PumpState::READING: {
                const auto readStatus = co_await readUntilTerminal();

                if ( readStatus == UVStatus::ERROR_CANCELED ) {
                    tryClose();
                    state = PumpState::COMPLETE;
                } else {
                    if ( readStatus == UVStatus::END_OF_FILE ) {
                        log::info( "netsession: client disconnected" );
                    } else {
                        log::warning( "netsession: client read failed: {}", uvStatusString( readStatus ) );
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

auto NetSession::readUntilTerminal() -> Task<UVStatus> {
    while ( true ) {
        auto message = co_await _bridge.read();

        if ( message._status != UVStatus::OK ) {
            co_return message._status;
        }

        _incoming.push( std::move( message._payload ) );
    }
}

auto NetSession::writer( uint64_t tickrate ) -> Task<void> {
    while ( true ) {
        const auto timeoutStatus = co_await _bridge.timeout( tickrate );

        if ( timeoutStatus != UVStatus::OK ) {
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
        auto sendStatus = UVStatus{ UVStatus::OK };

        while ( sendStatus == UVStatus::OK ) {
            auto message = _outgoing.tryPop();

            if ( !message ) {
                break;
            }

            sendStatus = co_await _bridge.send( std::move( *message ) );
        }

        if ( sendStatus != UVStatus::OK && sendStatus != UVStatus::ERROR_CANCELED &&
             sendStatus != UVStatus::ERROR_NOT_CONNECTED ) {
            _sessionError = sendStatus;
            _status = NetSessionStatus::FAILED;
            _bridge.close();
        }
    }

    _writerDone = true;
}

}  // namespace tire
