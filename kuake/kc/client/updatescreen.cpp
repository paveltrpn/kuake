module;

#include <memory>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>

module client : updatescreen;

import context;
import log;
import program;
import time;
import graph;
import console;
import protocol;

import : client;
import : render;

namespace tire {

namespace {

//
uint32_t currentFrame{ 0 };

}  // namespace

auto KuakeClient::preLoop() -> void {
    if ( !_scene.get() ) {
        tire::log::fatal( "No scene attached!!!" );
    }

    tire::log::notice( "Render loop starts here..." );
}

auto KuakeClient::updateScreen() -> void {
    auto& ctxHandle = tire::Context::instance();

    if ( ctxHandle.swapchainOutdated() ) {
        if ( !ctxHandle.recreateSwapchain() ) {
            return;
        }
    }

    // Acquire swapchain image before any submit. On failure nothing is
    // acquired and no semaphore will be signaled — skip the whole frame.
    if ( !ctxHandle.acquireImage( currentFrame ) ) {
        return;
    }

    _console->frameData( tire::Time::instance().frameTime() );
    _console->cameraPosData( _scene->camera()->eye() );
    _console->cameraAnglesData( _scene->camera()->azimuth(), _scene->camera()->elevation() );
    _console->eyeVectorData( _scene->camera()->look() );
    _console->keepaliveData( _clientState._keepaliveCount, _clientState._lastKeepaliveTime );

    _console->update();

    auto uploadSemaphore = VkSemaphore{};

    {
        auto uploadScope = ctxHandle.uploadCommandScope( currentFrame );

        uploadScope.begin();

        _console->uploadCmd( uploadScope.buffer(), currentFrame );

        uploadSemaphore = uploadScope.semaphores().front();

        uploadScope.end();
    }

    {
        auto renderScope = ctxHandle.renderCommandScope( currentFrame, uploadSemaphore );

        renderScope.begin();

        _scene->walk( renderScope.buffer(), tire::Time::instance().frameTime() );
        _console->drawCmd( renderScope.buffer(), currentFrame );

        renderScope.end();
    }

    _console->flush( currentFrame );

    currentFrame = ( currentFrame + 1 ) % ctxHandle.framesCount();
};

auto KuakeClient::postLoop() -> void {
    tire::log::info( "wait device idle..." );

    // We should wait for the logical device to finish operations
    // before exiting mainLoop and destroying the window.
    vkDeviceWaitIdle( tire::Context::instance().device() );
};

auto KuakeClient::attachScene( std::shared_ptr<tire::Scene> scene ) -> void {
    if ( _scene.get() ) {
        tire::log::fatal( "Can not attach scene twice!" );
    }

    _scene = std::move( scene );
}

}  // namespace tire
