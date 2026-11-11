module;

#include <format>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>

#define INFO_LABEL_POS_X -42.f
#define INFO_LABEL_POS_Y 38.0f

#define STRING_GAP 3.2f

#define CUBEPARAM_LABEL_POS_X 12.f
#define CUBEPARAM_LABEL_POS_Y 38.0f

module render : mainloop;

import context;
import log;
import program;
import graph;
import : rendervk;

namespace tire {

auto RenderVK::preLoop() -> void {
    if ( !_scene.get() ) {
        log::fatal()( "No scene attached!!!" );
    }

    log::notice()( "Render loop starts here..." );
}

auto RenderVK::frame() -> void {
    auto& ctxHandle = Context::instance();

    if ( _resizePending ) {
        _resizePending = false;

        if ( !ctxHandle.recreateSwapchain( _pendingWidth, _pendingHeight ) ) {
            return;
        }

    } else if ( ctxHandle.swapchainOutdated() ) {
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

    const auto duration = _timer.frameDuration<float>();
    const auto frameDuration = std::format( "Frame duration: {}", duration );

    _ui->label( INFO_LABEL_POS_X, INFO_LABEL_POS_Y - STRING_GAP * 0.0f, "Test vulkan." );
    _ui->label( INFO_LABEL_POS_X, INFO_LABEL_POS_Y - STRING_GAP * 1.0f, "If you see this message" );
    _ui->label( INFO_LABEL_POS_X, INFO_LABEL_POS_Y - STRING_GAP * 2.0f, "then texture image is" );
    _ui->label( INFO_LABEL_POS_X, INFO_LABEL_POS_Y - STRING_GAP * 3.0f, "properly loaded. " );
    _ui->label( INFO_LABEL_POS_X, INFO_LABEL_POS_Y - STRING_GAP * 4.0f, frameDuration );

    _ui->billboard( INFO_LABEL_POS_X - 1.5f, INFO_LABEL_POS_Y + 1.5f, 31.0f, STRING_GAP * 6.0f, 0.0f );

    _ui->label( CUBEPARAM_LABEL_POS_X, CUBEPARAM_LABEL_POS_Y - STRING_GAP * 0.0f, "(TODO) To adjust cube" );
    _ui->label( CUBEPARAM_LABEL_POS_X, CUBEPARAM_LABEL_POS_Y - STRING_GAP * 1.0f, "appearence press:" );
    _ui->label( CUBEPARAM_LABEL_POS_X, CUBEPARAM_LABEL_POS_Y - STRING_GAP * 2.0f, "\"n\" - next appearence" );
    _ui->label( CUBEPARAM_LABEL_POS_X, CUBEPARAM_LABEL_POS_Y - STRING_GAP * 3.0f, "\"p\" - previous appearence" );

    _ui->billboard( CUBEPARAM_LABEL_POS_X - 1.5f, CUBEPARAM_LABEL_POS_Y + 1.5f, 30.0f, STRING_GAP * 5.0f, 0.0f );

    auto uploadSemaphore = VkSemaphore{};

    {
        auto uploadScope = ctxHandle.uploadCommandScope( _currentFrame );

        uploadScope.begin();

        _ui->upload( uploadScope.buffer(), _currentFrame );

        uploadSemaphore = uploadScope.semaphores().front();

        uploadScope.end();
    }

    {
        auto renderScope = ctxHandle.renderCommandScope( _currentFrame, uploadSemaphore );

        renderScope.begin();

        _scene->walk( renderScope.buffer(), _timer.frameDuration<float>() );
        // _testBox->draw( renderScope.buffer(), _timer.floatFrameDuration() );
        _ui->draw( renderScope.buffer(), _currentFrame );

        renderScope.end();
    }

    _ui->flush( _currentFrame );

    _currentFrame = ( _currentFrame + 1 ) % ctxHandle.framesCount();
};

auto RenderVK::postLoop() -> void {
    log::info()( "wait device idle..." );

    // We should wait for the logical device to finish operations
    // before exiting mainLoop and destroying the window.
    vkDeviceWaitIdle( Context::instance().device() );
};

}  // namespace tire
