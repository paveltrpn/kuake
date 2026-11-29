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
import protocol;

import : client;
import : testscene;

namespace tire {

constexpr auto d_serverHost = std::string_view{ "127.0.0.1" };
constexpr auto d_serverPort = uint16_t{ 45454 };

auto KuakeClient::loop() -> void {
    // Server connection session: its coroutines run on the libuv thread,
    // the render loop below only talks to them via the non-blocking
    // session API.
    _session.connect( std::string{ d_serverHost }, d_serverPort );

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

    // Host_frame, actually.
    while ( _isRun ) {
        // glfwSetInputMode( _window, GLFW_CURSOR, GLFW_CURSOR_HIDDEN );
        // glfwGetWindowSize( _window, &width, &height );
        // glfwSetCursorPos( _window, static_cast<double>( width ) * 0.5, static_cast<double>( height ) * 0.5 );
        // glfwSetInputMode( _window, GLFW_CURSOR, GLFW_CURSOR_NORMAL );

        // Collect key events from callbacks.
        pollEvents();

        sendKeyEvents();

        tire::EngControl::execute();

        const auto newTime = tire::Time::instance().sysDoubleTime();
        const auto frameDt = newTime - oldTime;
        oldTime = newTime;

        tire::Time::instance().hostAdvanceTime( frameDt );

        readFromServer();

        sendSpawnMe();

        sendKeepAlive();

        updateScreen();
    }

    postLoop();

    // Rejects new session work; the uv-thread coroutines are joined by the
    // NetSession destructor when this object dies.
    _session.close();

    windowShouldClose();
}

auto KuakeClient::sendKeyEvents() -> void {
    // Always collect first: the latched key and view angle state stays
    // fresh even while the client is not connected or not spawned yet.
    const auto intent = collect();

    // Game traffic flows only while the session is connected and the
    // signon is done, same gating as the keepalives.
    if ( _session.status() != NetSessionStatus::CONNECTED ) {
        return;
    }

    if ( _clientState._signonState != sproto::SignonEnum::SPAWNED ) {
        return;
    }

    const auto cmd = sproto::buildUserCmd( intent, _clientState._nextUserCmdSequence );

    // Encode: the encode parameter is the wire clientTime per spec, the
    // cmd's own field is only meaningful after a decode.
    const auto payload = sproto::encodeUserCmd( cmd, static_cast<float>( tire::Time::sysDoubleTime() ) );

    const auto sendStatus = _session.trySend( payload );

    // Bump the sequence only on a successful queue: a failed send stays
    // silent and retries next frame with the same sequence.
    if ( sendStatus == 0 ) {
        ++_clientState._nextUserCmdSequence;
    }
}

auto KuakeClient::sendSpawnMe() -> void {
    if ( _session.status() != NetSessionStatus::CONNECTED ) {
        return;
    }

    // Send only while ALONE; SENT waits for the server reply, SPAWNED is
    // done.
    if ( _clientState._signonState != sproto::SignonEnum::ALONE ) {
        return;
    }

    // Build signon spawn request: [SIGNON][SPAWN_ME]
    _clientState._sendBuffer.flush();

    _clientState._sendBuffer.writeByte( sproto::GameMsgType::SIGNON );
    _clientState._sendBuffer.writeUint32( sproto::d_sigonSpawnMe );

    // A non-zero send result stays silent, the state stays ALONE and the
    // next frame retries; a queued request moves the state to SENT to wait
    // for the server reply.
    const auto sendStatus = _session.trySend( _clientState._sendBuffer.data() );

    if ( sendStatus == 0 ) {
        _clientState._signonState = sproto::SignonEnum::SENT;

        log::info( "kc: signon spawn-me request sent" );
    }
}

auto KuakeClient::sendKeepAlive() -> void {
    // Game traffic starts only after the signon is done; previously the
    // connected transport status implied it.
    if ( _clientState._signonState != sproto::SignonEnum::SPAWNED ) {
        return;
    }

    // Send: pace keepalives against the fixed delay while connected. A
    // non-zero send result stays silent, the drain step reports the
    // terminal state.
    const auto now = tire::Time::sysDoubleTime();

    if ( now - static_cast<double>( _clientState._lastKeepaliveSentTime ) >=
         sproto::d_keepaliveDelayMilliseconds / 1000.0 ) {
        _clientState._sendBuffer.flush();

        // Build keepalive msg: [SNAPSHOT][keepalive mark][NOW TIME]
        _clientState._sendBuffer.writeByte( sproto::GameMsgType::SNAPSHOT );
        _clientState._sendBuffer.writeUint32( sproto::d_keepaliveMark );
        _clientState._sendBuffer.writeFloat( static_cast<float>( now ) );

        const auto sendStatus = _session.trySend( _clientState._sendBuffer.data() );

        if ( sendStatus == 0 ) {
            _clientState._lastKeepaliveSentTime = static_cast<float>( now );
        }
    }
}

auto KuakeClient::updateState( std::span<std::byte> payload ) -> void {
    // DEAR AGENT: Do not touch this.
    // if ( payload.empty() ) {
    //     return std::unexpected( ParseError::InsufficientData );
    // }

    const auto type = static_cast<sproto::GameMsgType>( std::to_integer<uint8_t>( payload.front() ) );

    switch ( type ) {
        case sproto::GameMsgType::SNAPSHOT: {
            const auto mark = msgcodec::readUint32( payload, 1 );

            if ( !mark ) {
                log::warning( "kc: short snapshot message" );
                break;
            }

            if ( *mark != sproto::d_keepaliveMark ) {
                // A real game snapshot: decode and store latest-wins, a
                // decode failure warns and drops the message.
                const auto snapshot = sproto::decodeSnapshot( payload );

                if ( !snapshot ) {
                    log::warning( "kc: malformed snapshot message, dropped" );
                    break;
                }

                _clientState._lastSnapshot = *snapshot;

                break;
            }

            const auto keepalive = msgcodec::readFloat( payload, 5 );

            if ( !keepalive ) {
                log::warning( "kc: unexpected keepalive message" );
                break;
            }

            ++_clientState._keepaliveCount;

            _clientState._lastKeepaliveTime = *keepalive;

            break;
        }

        case sproto::GameMsgType::MOVE: {
            break;
        }

        case sproto::GameMsgType::SIGNON: {
            // But we are already spawned?
            log::warning( "kc: receive signon when already spawned." );
            break;
        }

        default: {
            break;
        }
    }
}

auto KuakeClient::readFromServer() -> void {
    // Drain: pop every queued incoming message. UV_EAGAIN (alive and empty)
    // and UV_ENOTCONN (never connected) are the normal ways out. The drain
    // runs before any transport status check so frames queued before a
    // terminal error are not skipped.
    while ( true ) {
        auto message = _session.tryPop();

        // NOTE: Signal that queue is empty, strange and unclear, change it.
        if ( message._status == UV_EAGAIN ) {
            break;
        }

        if ( message._status == UV_ENOTCONN ) {
            break;
        }

        if ( message._status != 0 ) {
            // Any other status carries the terminal session error, log it once.
            if ( !_clientState._failureLogged ) {
                _clientState._failureLogged = true;

                log::warning( "kc: network session failed: {}", uv_strerror( message._status ) );
            }

            break;
        }

        switch ( _clientState._signonState ) {
            case sproto::SignonEnum::ALONE: {
                // Before the spawn-me request is queued the server sends
                // nothing, so any message here is unexpected.
                log::warning( "kc: unexpected message before signon, dropped" );

                break;
            }

            case sproto::SignonEnum::SENT: {
                const auto type =
                    static_cast<sproto::GameMsgType>( std::to_integer<uint8_t>( message._payload.front() ) );

                if ( type != sproto::GameMsgType::SIGNON ) {
                    log::warning( "kc: unexpected message before signon, dropped" );

                    continue;
                }

                const auto code = msgcodec::readUint32( message._payload, 1 );

                if ( !code ) {
                    log::warning( "kc: short signon message, dropped" );

                    continue;
                }

                if ( *code == sproto::d_sigonSpawnAccepted ) {
                    _clientState._signonState = sproto::SignonEnum::SPAWNED;

                    log::info( "kc: spawn accepted" );

                    continue;
                }

                if ( *code == sproto::d_sigonKickMe ) {
                    log::warning( "kc: signon kick received" );

                    _isRun = false;

                    continue;
                }

                log::warning( "kc: unexpected signon reply code, dropped" );

                break;
            }

            case sproto::SignonEnum::SPAWNED: {
                updateState( message._payload );

                break;
            }
        }
    }
}

}  // namespace tire
