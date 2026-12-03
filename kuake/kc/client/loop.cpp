module;

#include <memory>
#include <uv.h>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>

export module client : loop;

import common;
import engcontrol;
import log;
import time;
import transport;
import protocol;

import : client;
import : testscene;

namespace tire {

constexpr auto d_serverHost = std::string_view{ "127.0.0.1" };
constexpr auto d_serverPort = uint16_t{ 45454 };

auto KuakeClient::preLoop() -> void {
    // Server connection session: its coroutines run on the libuv thread,
    // the render loop below only talks to them via the non-blocking
    // session API.
    _session.startClient( std::string{ d_serverHost }, d_serverPort );

    // Paks are loaded in the constructor, the bsp test scene is built
    // from them before the render loop starts. The level locale is kept
    // around for the client-driven BSP draw pass in updateScreen.
    const auto bsp = bspScene( _paks );

    attachScene( bsp._scene );

    _levelLocale = bsp._levelLocale;
}

auto KuakeClient::loop() -> void {
    preLoop();

    tire::log::notice( "Render loop starts here..." );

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
}

auto KuakeClient::postLoop() -> void {
    tire::log::info( "Post loop, wait device idle..." );

    // We should wait for the logical device to finish operations
    // before exiting mainLoop and destroying the window.
    vkDeviceWaitIdle( tire::Context::instance().device() );

    // Rejects new session work; the uv-thread coroutines are joined by the
    // NetSession destructor when this object dies.
    _session.close();

    windowShouldClose();
};

auto KuakeClient::attachScene( std::shared_ptr<tire::Scene> scene ) -> void {
    if ( _scene.get() ) {
        tire::log::fatal( "Can not attach scene twice!" );
    }

    _scene = std::move( scene );
}

}  // namespace tire
