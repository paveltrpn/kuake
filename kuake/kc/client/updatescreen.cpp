module;

#include <memory>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>

module client : updatescreen;

import algebra;
import context;
import log;
import program;
import time;
import graph;
import console;
import level;
import protocol;

import : client;
import : render;

namespace tire {

// Quake units to scene units scale: 1 scene unit is roughly a player
// height (56-64 qu), so eye height 22 qu ~ 0.34 and run speed 320 qu/s
// ~ 5 u/s. Tunable.
constexpr auto d_worldScale = float{ 1.0f / 64.0f };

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

    // Apply the latest server snapshot to the scene camera before the
    // console billboard reads it, so the display reflects server state.
    // Azimuth maps yaw as azim = 90 - yaw: server forward at yaw is
    // (cos yaw, sin yaw), camera look at elevation 0 is (sin azim,
    // cos azim); pitch and elevation share the positive-up sign.
    if ( _clientState._lastSnapshot.has_value() ) {
        const auto& snapshot = _clientState._lastSnapshot.value();

        const auto eye = algebra::vector3f{ snapshot._origin[0] * d_worldScale,
                                            snapshot._origin[1] * d_worldScale,
                                            snapshot._origin[2] * d_worldScale + static_cast<float>( d_defaultViewHeight ) * d_worldScale };

        _scene->camera()->setEye( eye );

        _scene->camera()->setAzimuth( 90.0f - snapshot._viewAngles[1] );

        _scene->camera()->setElevation( snapshot._viewAngles[0] );
    }

    _console->frameData( tire::Time::instance().frameTime() );
    _console->cameraPosData( _scene->camera()->eye() );
    _console->cameraAnglesData( _scene->camera()->azimuth(), _scene->camera()->elevation() );
    _console->eyeVectorData( _scene->camera()->look() );
    _console->keepaliveData( _clientState._keepaliveCount, _clientState._lastKeepaliveTime );

    if ( _clientState._lastSnapshot.has_value() ) {
        const auto& snapshot = _clientState._lastSnapshot.value();

        _console->snapshotData( true,
                                snapshot._sequence,
                                snapshot._serverTime,
                                algebra::vector3f{ snapshot._origin[0], snapshot._origin[1], snapshot._origin[2] },
                                algebra::vector3f{ snapshot._velocity[0], snapshot._velocity[1], snapshot._velocity[2] },
                                algebra::vector3f{ snapshot._viewAngles[0], snapshot._viewAngles[1], snapshot._viewAngles[2] } );
    } else {
        _console->snapshotData( false, 0u, 0.0f, {}, {}, {} );
    }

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

        // Client-driven BSP draw pass: the scene walk handles mdl drawables
        // and safely skips the BSP leaves, so the level locale is traversed
        // here with the BSP visitor after it.
        if ( _levelLocale ) {
            auto bspVisitor = tire::BspDrawVisitor{ renderScope.buffer(), _scene->camera()->projectionMatrix(),
                                                    _scene->camera()->viewMatrix() };

            _levelLocale->accept( bspVisitor );
        }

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
