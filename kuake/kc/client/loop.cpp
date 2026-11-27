module;

#include <memory>
#include <vector>
#include <uv.h>
#include <span>

export module client : loop;

import common;
import engcontrol;
import log;
import pak;
import time;
import transport;

import : client;
import : sessiondef;
import : testscene;

namespace tire {

auto KuakeClient::loop() -> void {
    // Server connection session: its coroutines run on the libuv thread,
    // the render loop below only talks to them via the non-blocking
    // session API.
    _session.connect( std::string{ kServerHost }, kServerPort );

    // All pak work happens here, before the render loop: every *.pak
    // file from the id directory is loaded at startup and the mdl test
    // scene is built from it. The id directory defaults to
    // basePath()/id1 and can be overridden with --id_dir.
    auto idDir = kDefaultIdPath;

    if ( _id1Path.has_value() ) {
        idDir = _id1Path.value();
    }

    auto paks = std::make_shared<tire::PakCollection>( idDir );

    if ( _listPakEntries ) {
        listPakEntries( paks );
    }

    auto scene = mdlScene( paks );

    attachScene( std::move( scene ) );

    preLoop();

    auto oldTime = tire::Time::instance().sysDoubleTime();

    while ( _isRun ) {
        // glfwSetInputMode( _window, GLFW_CURSOR, GLFW_CURSOR_HIDDEN );
        // glfwGetWindowSize( _window, &width, &height );
        // glfwSetCursorPos( _window, static_cast<double>( width ) * 0.5, static_cast<double>( height ) * 0.5 );
        // glfwSetInputMode( _window, GLFW_CURSOR, GLFW_CURSOR_NORMAL );

        pollEvents();

        tire::EngControl::execute();

        const auto newTime = tire::Time::instance().sysDoubleTime();
        const auto frameDt = newTime - oldTime;
        oldTime = newTime;

        tire::Time::instance().hostAdvanceTime( frameDt );

        // Not inside hostFrame(): it early-returns on swapchain and acquire
        // failures and must not stall the keepalive traffic.
        pumpNetSession();

        sendHandshake();

        sendKeepAlive();

        hostFrame();
    }

    postLoop();

    // Rejects new session work; the uv-thread coroutines are joined by the
    // NetSession destructor when this object dies.
    _session.close();

    windowShouldClose();
}

auto KuakeClient::sendHandshake() -> void {
    if ( _session.status() != NetSessionStatus::CONNECTED ) {
        return;
    }

    if ( _networkState != KlientStateEnum::ALONE ) {
        return;
    }

    if ( _handshakeSent ) {
        return;
    }

    // Build the CCREQ_CONNECT request: [HANDSHAKE][CONNECT]["QUAKE" + NUL]
    // [version].
    _sendBuffer.flush();

    _sendBuffer.writeByte( GameMsgType::HANDSHAKE );
    _sendBuffer.writeByte( static_cast<uint8_t>( HandshakeCode::CONNECT ) );
    _sendBuffer.writeString( kHandshakeMagic );
    _sendBuffer.writeByte( kHandshakeProtocolVersion );

    if ( !_sendBuffer.check() ) {
        log::warning( "kc: handshake request does not fit the send buffer" );

        return;
    }

    // A non-zero send result stays silent, the send-once guard stays false
    // and the next frame retries.
    const auto sendStatus = _session.trySend( _sendBuffer.data() );

    if ( sendStatus == 0 ) {
        _handshakeSent = true;

        log::info( "kc: handshake request sent, version = {}", kHandshakeProtocolVersion );
    }
}

auto KuakeClient::sendKeepAlive() -> void {
    // Game traffic starts only after the handshake is done; previously the
    // connected transport status implied the handshake.
    if ( _networkState != KlientStateEnum::HANDHAKE_DONE ) {
        return;
    }

    // Send: pace keepalives against the fixed delay while connected. A
    // non-zero send result stays silent, the drain step reports the
    // terminal state.
    const auto now = tire::Time::sysDoubleTime();

    if ( now - static_cast<double>( _lastKeepaliveSentTime ) >= kKeepaliveDelayMilliseconds / 1000.0 ) {
        _sendBuffer.flush();

        // Build keepalive msg: [KEEPALIVE][NOW TIME]
        _sendBuffer.writeByte( GameMsgType::KEEPALIVE );
        _sendBuffer.writeFloat( static_cast<float>( now ) );

        if ( !_sendBuffer.check() ) {
            log::warning( "kc: keepalive does not fit the send buffer" );

            return;
        }

        const auto sendStatus = _session.trySend( _sendBuffer.data() );

        if ( sendStatus == 0 ) {
            _lastKeepaliveSentTime = static_cast<float>( now );

            log::info( "kc: keepalive sent, time = {:.3f} s", static_cast<float>( now ) );
        }
    }
}

auto KuakeClient::updateState( std::span<std::byte> payload ) -> void {
    // DEAR AGENT: Do not touch this.
    // if ( payload.empty() ) {
    //     return std::unexpected( ParseError::InsufficientData );
    // }

    const auto type = static_cast<GameMsgType>( std::to_integer<uint8_t>( payload.front() ) );

    switch ( type ) {
        case GameMsgType::KEEPALIVE: {
            const auto keepalive = msgcodec::readFloat( payload, 1 );

            if ( !keepalive ) {
                log::warning( "ks: unexpected keepalive message" );
                break;
            }

            ++_keepaliveCount;

            _lastKeepaliveTime = *keepalive;

            const auto age = tire::Time::sysDoubleTime() - static_cast<double>( *keepalive );

            log::info( "kc: keepalive #{} received, time = {:.3f} s, age = {:.3f} s", _keepaliveCount, *keepalive,
                       age );

            break;
        }

        case GameMsgType::SNAPSHOT: {
            break;
        }

        case GameMsgType::MOVE: {
            break;
        }

        default: {
            break;
        }
    }
}

auto KuakeClient::pumpNetSession() -> void {
    // Drain: pop every queued incoming frame. UV_EAGAIN (alive and empty)
    // and UV_ENOTCONN (never connected) are the normal ways out.
    while ( true ) {
        if ( _session.status() != NetSessionStatus::CONNECTED ) {
            break;
        }

        auto message = _session.tryPop();

        if ( message._status == UV_EAGAIN || message._status == UV_ENOTCONN ) {
            break;
        }

        if ( message._status != 0 ) {
            // Any other status carries the terminal session error, log it once.
            if ( !_failureLogged ) {
                _failureLogged = true;

                log::warning( "kc: network session failed: {}", uv_strerror( message._status ) );
            }

            break;
        }

        switch ( _networkState ) {
            case KlientStateEnum::ALONE: {
                const auto type = static_cast<GameMsgType>( std::to_integer<uint8_t>( message._payload.front() ) );

                if ( type != GameMsgType::HANDSHAKE ) {
                    log::warning( "kc: unexpected message before handshake, dropped" );

                    break;
                }

                const auto code = static_cast<HandshakeCode>( std::to_integer<uint8_t>( message._payload[1] ) );

                switch ( code ) {
                    case HandshakeCode::ACCEPT: {
                        _networkState = KlientStateEnum::HANDHAKE_DONE;

                        log::info( "kc: handshake accepted" );

                        break;
                    }

                    case HandshakeCode::REJECT: {
                        log::warning( "kc: handshake rejected" );
                        const auto reason = msgcodec::readString( message._payload, 2 );

                        if ( reason ) {
                            log::warning( "reason: {}", *reason );
                        }

                        _networkState = KlientStateEnum::HANDHSAKE_REFUSED;

                        _isRun = false;

                        break;
                    }

                    default: {
                        log::warning( "kc: unexpected handshake reply code, dropped" );
                        _isRun = false;

                        break;
                    }
                }
            }

            case KlientStateEnum::HANDHAKE_DONE: {
                updateState( message._payload );

                break;
            }

            case KlientStateEnum::HANDHSAKE_REFUSED: {
                // The app is exiting by now.
                break;
            }
        }
    }
}

}  // namespace tire
