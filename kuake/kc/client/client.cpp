module;

#include <condition_variable>
#include <coroutine>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <optional>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <uv.h>

#include <GLFW/glfw3.h>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

export module client : client;

import engcontrol;
import context;
import graph;
import log;
import mdl;
import pak;
import process;
import program;
import render;
import transport;
import : keys;

import : session;
import : testscene;

// ============================================================================
// ============== KuakeClient =================================================
// ============================================================================

export struct KuakeClient final {
    KuakeClient( const KuakeClient& other ) = delete;
    KuakeClient( KuakeClient&& other ) = delete;
    auto operator=( const KuakeClient& other ) -> KuakeClient& = delete;
    auto operator=( KuakeClient&& other ) -> KuakeClient& = delete;

    KuakeClient( int argc, char** argv ) {
        parseCmdLineArgs( argc, argv );

        // Initialize EngControl singleton.
        tire::EngControl::init();

        tire::EngControl::addCommand( "quit", [this]( const tire::CmdArgs& args ) -> void {
            //
            _isRun = false;
        } );

        // Default id directory can only be resolved after EngControl init.
        kDefaultIdPath = tire::EngControl::basePath() / "id1";

        initWindowAndContext();

        // Initialize RenderVK object. At this point vulkan context
        // must exist.
        _render = std::make_unique<tire::Render>();

        initWindowCallbacks();
    }

    ~KuakeClient() {
        _render.reset();

        tire::Context::instance().releaseContext();

        terminateWindow();
    }

    auto loop() -> void {
        // Minimal usage example: spawn the default ks server with no
        // arguments, the net session below absorbs its startup latency.
        auto process = tire::Process{};
        process.start( "" );

        // Server conection bridge.
        //
        // The network session runs on the bridge's own libuv thread, the
        // render loop below is untouched by it.
        auto bridge = tire::TcpBridge{};
        auto sessionCompletion = ClientSessionCompletion{};
        auto session = runNetSession( &bridge, &sessionCompletion );
        // TODO: maybe initial suspend never?
        session.start();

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

        _render->attachScene( std::move( scene ) );

        _render->preLoop();

        while ( _isRun ) {
            // glfwSetInputMode( _window, GLFW_CURSOR, GLFW_CURSOR_HIDDEN );
            // glfwGetWindowSize( _window, &width, &height );
            // glfwSetCursorPos( _window, static_cast<double>( width ) * 0.5, static_cast<double>( height ) * 0.5 );
            // glfwSetInputMode( _window, GLFW_CURSOR, GLFW_CURSOR_NORMAL );

            pollEvents();

            process.pump();

            tire::EngControl::execute();

            _render->frame();
        }

        _render->postLoop();

        bridge.close();

        windowShouldClose();

        std::unique_lock lock{ sessionCompletion._mutex };
        sessionCompletion._condition.wait( lock, [&sessionCompletion]() -> bool {
            //
            return sessionCompletion._finished;
        } );
        lock.unlock();

        if ( session.exception() ) {
            tire::log::error()( "kc: network session terminated by exception" );
        }

        // Join the event loop thread before the completed session frame is
        // destroyed by ~Task: the coroutine now runs to completion on that thread.
        // _bridge.reset();

        process.kill();
    }

private:
    // Input entry points, called directly from the GLFW callbacks.
    auto eventWithKeycode( tire::KeyCode key, bool down, int keycode ) -> void;
    auto mouseMotion( int dx, int dy ) -> void;

    // GLFW related.
    auto initWindowAndContext() -> void;
    auto initWindowCallbacks() -> void;

    auto pollEvents() -> void;
    auto windowShouldClose() -> void;
    auto terminateWindow() -> void;

    auto parseCmdLineArgs( int argc, char** argv ) -> void {
        for ( size_t i{ 1 }; i < static_cast<size_t>( argc ); ++i ) {
            const auto arg = std::string{ argv[i] };

            if ( arg == "--help" ) {
                printHelp();

                std::exit( 0 );
            }

            if ( arg == "--id_dir" ) {
                if ( ( i + 1 ) >= static_cast<size_t>( argc ) ) {
                    throw std::runtime_error( "client: --id_dir requires a path argument" );
                }

                ++i;

                _id1Path = std::string{ argv[i] };

                continue;
            }

            if ( arg == "--paklist" ) {
                _listPakEntries = true;

                continue;
            }

            tire::log::warning()( "client: unknown command line argument \"{}\"", arg );
        }
    }

    auto printHelp() -> void {
        std::println( "usage: kc [options]" );
        std::println( "" );
        std::println( "options:" );
        std::println( "  --id_dir <path>  path to the id1 directory (default: <base_path>/id1)" );
        std::println( "  --paklist        list all pak entries at startup, then run normally" );
        std::println( "  --help           print this help and exit" );
    }

    auto listPakEntries( const std::shared_ptr<tire::PakCollection>& paks ) -> void {
        for ( const auto& pak : paks->paks() ) {
            const auto entries = pak->entries();

            std::println( "pak: {} ({} entries)", pak->path().string(), entries.size() );

            for ( const auto& entry : entries ) {
                std::println( "  {} ({} bytes)", entry._name, entry._size );
            }
        }
    }

    // Runs alongside the render loop: connects to the ks server with retry,
    // handshakes, then pings every fixed delay and logs each received pong.
    auto runNetSession( tire::TcpBridge* bridge, ClientSessionCompletion* completion ) -> tire::Task<int> {
        auto state{ NetSessionState::CONNECTING };
        auto failureStatus{ 0 };
        auto pingCount{ size_t{ 0 } };

        while ( state != NetSessionState::COMPLETE && state != NetSessionState::FAILED &&
                state != NetSessionState::TRANSPORT_FAILED ) {
            switch ( state ) {
                case NetSessionState::CONNECTING: {
                    const auto connectStatus = co_await bridge->connect( std::string{ kServerHost }, kServerPort,
                                                                         tire::TcpBridgeRetryOptions{} );

                    if ( connectStatus != 0 ) {
                        failureStatus = connectStatus;
                        state = NetSessionState::TRANSPORT_FAILED;
                        break;
                    }

                    tire::log::info()( "kc: connected to {}:{}", kServerHost, kServerPort );

                    state = NetSessionState::SENDING_HANDSHAKE;
                    break;
                }

                case NetSessionState::SENDING_HANDSHAKE: {
                    const auto sendStatus = co_await bridge->send( toPayload( kHandshakeFromKc ) );

                    if ( sendStatus != 0 ) {
                        failureStatus = sendStatus;
                        state = NetSessionState::TRANSPORT_FAILED;
                        break;
                    }

                    state = NetSessionState::RECEIVING_HANDSHAKE;
                    break;
                }

                case NetSessionState::RECEIVING_HANDSHAKE: {
                    const auto message = co_await bridge->read();

                    if ( message._status != 0 ) {
                        failureStatus = message._status;
                        state = NetSessionState::TRANSPORT_FAILED;
                        break;
                    }

                    const auto handshake = payloadToString( message._payload );

                    if ( handshake != kHelloFromKs ) {
                        tire::log::warning()( "kc: unexpected handshake reply \"{}\"", handshake );
                        state = NetSessionState::FAILED;
                        break;
                    }

                    tire::log::info()( "kc: handshake done, pinging every {} ms", kPingDelayMilliseconds );

                    state = NetSessionState::PING_DELAY;
                    break;
                }

                case NetSessionState::PING_DELAY: {
                    const auto delayStatus = co_await bridge->delay( kPingDelayMilliseconds );

                    if ( delayStatus == UV_ECANCELED ) {
                        state = NetSessionState::COMPLETE;
                        break;
                    }

                    if ( delayStatus != 0 ) {
                        failureStatus = delayStatus;
                        state = NetSessionState::TRANSPORT_FAILED;
                        break;
                    }

                    state = NetSessionState::SENDING_PING;
                    break;
                }

                case NetSessionState::SENDING_PING: {
                    const auto sendStatus = co_await bridge->send( toPayload( kPing ) );

                    if ( sendStatus != 0 ) {
                        failureStatus = sendStatus;
                        state = NetSessionState::TRANSPORT_FAILED;
                        break;
                    }

                    state = NetSessionState::RECEIVING_PONG;
                    break;
                }

                case NetSessionState::RECEIVING_PONG: {
                    const auto message = co_await bridge->read();

                    if ( message._status == UV_ECANCELED ) {
                        state = NetSessionState::COMPLETE;
                        break;
                    }

                    if ( message._status == UV_EOF || message._status == UV_ECONNRESET ) {
                        tire::log::warning()( "kc: server gone" );
                        state = NetSessionState::FAILED;
                        break;
                    }

                    if ( message._status != 0 ) {
                        failureStatus = message._status;
                        state = NetSessionState::TRANSPORT_FAILED;
                        break;
                    }

                    const auto payload = payloadToString( message._payload );

                    if ( payload != kPong ) {
                        tire::log::warning()( "kc: unexpected message \"{}\"", payload );
                        state = NetSessionState::FAILED;
                        break;
                    }

                    ++pingCount;

                    tire::log::info()( "kc: pong #{} received", pingCount );

                    state = NetSessionState::PING_DELAY;
                    break;
                }

                case NetSessionState::COMPLETE:
                case NetSessionState::FAILED:
                case NetSessionState::TRANSPORT_FAILED: {
                    break;
                }
            }
        }

        switch ( state ) {
            case NetSessionState::FAILED: {
                tire::log::warning()( "kc: network session failed, server gone" );

                break;
            }

            case NetSessionState::TRANSPORT_FAILED: {
                tire::log::warning()( "kc: transport failure: {}", uv_strerror( failureStatus ) );

                break;
            }

            case NetSessionState::CONNECTING:
            case NetSessionState::SENDING_HANDSHAKE:
            case NetSessionState::RECEIVING_HANDSHAKE:
            case NetSessionState::PING_DELAY:
            case NetSessionState::SENDING_PING:
            case NetSessionState::RECEIVING_PONG:
            case NetSessionState::COMPLETE: {
                break;
            }
        }

        {
            const std::scoped_lock lock{ completion->_mutex };
            completion->_finished = true;
        }

        completion->_condition.notify_all();

        if ( state == NetSessionState::COMPLETE ) {
            co_return 0;
        }

        co_return 1;
    }

private:
    bool _isRun{ true };

    GLFWwindow* _window{};
    GLFWmonitor* _monitor{};

    std::unique_ptr<tire::Render> _render{};

    std::optional<std::string> _id1Path{ std::nullopt };
    std::string kDefaultIdPath{};
    bool _listPakEntries{ false };
};
