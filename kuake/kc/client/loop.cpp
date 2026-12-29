module;

#include <string_view>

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

namespace tire {

auto KuakeClient::preLoop() -> void {
    _session.startClient( std::string{ sproto::d_serverHost }, sproto::d_serverPort );

    _level->loadLevel( sproto::d_defaultMap );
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

        tire::EngineControl::execute();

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

}  // namespace tire
