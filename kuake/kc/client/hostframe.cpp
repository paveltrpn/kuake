module;

#include <format>
#include <memory>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>

#define INFO_LABEL_POS_X -42.f
#define INFO_LABEL_POS_Y 38.0f

#define STRING_GAP 3.2f

#define CUBEPARAM_LABEL_POS_X 11.f
#define CUBEPARAM_LABEL_POS_Y 39.0f

module client : hostframe;

import context;
import log;
import program;
import graph;
import console;

import : client;
import : timer;
import : render;

namespace tire {

auto KuakeClient::preLoop() -> void {
    if ( !_scene.get() ) {
        tire::log::fatal()( "No scene attached!!!" );
    }

    tire::log::notice()( "Render loop starts here..." );
}

auto KuakeClient::hostFrame() -> void {
    auto& ctxHandle = tire::Context::instance();

    if ( ctxHandle.swapchainOutdated() ) {
        if ( !ctxHandle.recreateSwapchain() ) {
            return;
        }
    }

    // Acquire swapchain image before any submit. On failure nothing is
    // acquired and no semaphore will be signaled — skip the whole frame.
    if ( !ctxHandle.acquireImage( _currentFrame ) ) {
        return;
    }

    // Update global timer
    _timer.update();

    _console->frameData( _timer.frameDuration<float>() );
    _console->cameraPosData( _scene->camera()->eye() );
    _console->cameraAnglesData( _scene->camera()->azimuth(), _scene->camera()->elevation() );
    _console->eyeVectorData( _scene->camera()->look() );

    _console->label( CUBEPARAM_LABEL_POS_X, CUBEPARAM_LABEL_POS_Y - STRING_GAP * 0.0f,
                std::format( "pos: {:.1f} {:.1f} {:.1f}", _scene->camera()->eye().x(), _scene->camera()->eye().y(),
                             _scene->camera()->eye().z() ) );
    _console->label( CUBEPARAM_LABEL_POS_X, CUBEPARAM_LABEL_POS_Y - STRING_GAP * 1.0f,
                std::format( "look: {:.1f} {:.1f} {:.1f}", _scene->camera()->look().x(), _scene->camera()->look().y(),
                             _scene->camera()->look().z() ) );
    _console->label( CUBEPARAM_LABEL_POS_X, CUBEPARAM_LABEL_POS_Y - STRING_GAP * 2.0f,
                std::format( "az: {:.1f} el: {:.1f}", _scene->camera()->azimuth(), _scene->camera()->elevation() ) );

    const auto duration = _timer.frameDuration<float>();
    _console->label( CUBEPARAM_LABEL_POS_X, CUBEPARAM_LABEL_POS_Y - STRING_GAP * 3.0f,
                std::format( "frame duration: {:.3f}", duration ) );

    _console->billboard( CUBEPARAM_LABEL_POS_X - 1.5f, CUBEPARAM_LABEL_POS_Y + 1.5f, 30.0f, STRING_GAP * 5.0f, 0.0f );

    auto uploadSemaphore = VkSemaphore{};

    {
        auto uploadScope = ctxHandle.uploadCommandScope( _currentFrame );

        uploadScope.begin();

        _console->upload( uploadScope.buffer(), _currentFrame );

        uploadSemaphore = uploadScope.semaphores().front();

        uploadScope.end();
    }

    {
        auto renderScope = ctxHandle.renderCommandScope( _currentFrame, uploadSemaphore );

        renderScope.begin();

        _scene->walk( renderScope.buffer(), _timer.frameDuration<float>() );
        _console->draw( renderScope.buffer(), _currentFrame );

        renderScope.end();
    }

    _console->flush( _currentFrame );

    _currentFrame = ( _currentFrame + 1 ) % ctxHandle.framesCount();
};

auto KuakeClient::postLoop() -> void {
    tire::log::info()( "wait device idle..." );

    // We should wait for the logical device to finish operations
    // before exiting mainLoop and destroying the window.
    vkDeviceWaitIdle( tire::Context::instance().device() );
};

auto KuakeClient::attachScene( std::shared_ptr<tire::Scene> scene ) -> void {
    if ( _scene.get() ) {
        tire::log::fatal()( "Can not attach scene twice!" );
    }

    _scene = std::move( scene );
}

}  // namespace tire
