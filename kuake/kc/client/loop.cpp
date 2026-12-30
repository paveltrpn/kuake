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

auto KuakeClient::loop() -> void {
    // Call NetSession::startClient() at startup.
    EngineControl::execute( "connect" );

    _level->loadLevel( sproto::d_defaultMap );

    log::notice( "Render loop starts here..." );

    auto oldTime = Time::sysDoubleTime();

    // Host_frame, actually.
    while ( _isRun ) {
        switch ( _session.status() ) {
            case NetSessionStatus::IDLE:
            case NetSessionStatus::CONNECTING: {
                break;
            }

            case NetSessionStatus::CONNECTED: {
                if ( _clientState._signonState == sproto::SignonEnum::ALONE ) {
                    sendSpawnMe();
                }

                break;
            }

            case NetSessionStatus::FAILED:
            case NetSessionStatus::CLOSED: {
                break;
            }

            default: {
                break;
            }
        }

        // Collect key events from callbacks.
        pollEvents();

        sendKeyEvents();

        // Execute commands collected in strings buffer.
        EngineControl::execute();

        const auto newTime = Time::sysDoubleTime();
        const auto frameDt = newTime - oldTime;
        oldTime = newTime;

        sendKeepAlive( newTime );

        Time::hostAdvanceTime( frameDt );

        readFromServer();

        updateScreen();
    }

    tire::log::info( "Post loop, wait device idle..." );

    // We should wait for the logical device to finish operations
    // before exiting mainLoop and destroying the window.
    vkDeviceWaitIdle( tire::Context::instance().device() );

    // Rejects new session work; the uv-thread coroutines are joined by the
    // NetSession destructor when this object dies.
    _session.close();

    windowShouldClose();
}

}  // namespace tire
