module;

#include <condition_variable>
#include <filesystem>
#include <memory>
#include <mutex>

export module client : loop;

import engcontrol;
import io;
import log;
import pak;
import transport;

import : client;
import : sessiondef;
import : testscene;
import : process;

namespace tire {

auto KuakeClient::startServer() -> void {
    const auto path = std::filesystem::read_symlink( "/proc/self/exe" ).parent_path() / "ks";

    if ( !std::filesystem::exists( path ) ) {
        tire::log::error( "kc: server executable not found: {}", path.string() );

        return;
    }

    _serverProcess = std::make_shared<Process>( tire::Scheduler::ptr() );
    _serverProcess->start( path.string(), "" );
}

auto KuakeClient::stopServer() -> void {
    _serverProcess->stop();
    _serverProcess.reset();
}

auto KuakeClient::loop() -> void {
    // Spawn the default ks server with no
    // arguments, the net session below absorbs its startup latency.
    startServer();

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

    attachScene( std::move( scene ) );

    preLoop();

    while ( _isRun ) {
        // glfwSetInputMode( _window, GLFW_CURSOR, GLFW_CURSOR_HIDDEN );
        // glfwGetWindowSize( _window, &width, &height );
        // glfwSetCursorPos( _window, static_cast<double>( width ) * 0.5, static_cast<double>( height ) * 0.5 );
        // glfwSetInputMode( _window, GLFW_CURSOR, GLFW_CURSOR_NORMAL );

        pollEvents();

        tire::EngControl::execute();

        hostFrame();
    }

    postLoop();

    bridge.close();

    windowShouldClose();

    std::unique_lock lock{ sessionCompletion._mutex };
    sessionCompletion._condition.wait( lock, [&sessionCompletion]() -> bool {
        //
        return sessionCompletion._finished;
    } );
    lock.unlock();

    if ( session.exception() ) {
        tire::log::error( "kc: network session terminated by exception" );
    }

    // Join the event loop thread before the completed session frame is
    // destroyed by ~Task: the coroutine now runs to completion on that thread.
    // bridge.close();

    stopServer();
}

}  // namespace tire
