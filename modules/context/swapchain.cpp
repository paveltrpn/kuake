module;

#include <algorithm>
#include <format>
#include <limits>
#include <memory>
#include <array>
#include <vector>

#define VK_USE_PLATFORM_XLIB_KHR
#include <vulkan/vulkan.h>
#include <vulkan/vk_enum_string_helper.h>

module context : swapchain;

import : context;
import : depthimage;

import engcontrol;
import log;

namespace tire {

auto Context::swapchainOutdated() const -> bool {
    //
    return _swapchainOutdated.load();
}

auto Context::markSwapchainOutdated() -> void {
    //
    _swapchainOutdated.store( true );
}

auto Context::makeSwapchain() -> void {
    log::info()(
        "surface capabilities minImageCount: {}, "
        "maxImageCount: {}",
        surfaceCapabilities().minImageCount, surfaceCapabilities().maxImageCount );

    // NOTE: Warning from validation layers:
    // A Swapchain is being created with minImageCount set to 2, which means double buffering
    // is going to be used. Using double buffering and vsync locks rendering to an integer
    // fraction of the vsync rate. In turn, reducing the performance of the application if
    // rendering is slower than vsync. Consider setting minImageCount to 3 to use
    // triple buffering to maximize performance in such cases.
    // Skip all logic above, just use value from cvar
    _framesCount = EngControl::cvar()->_vid_frame_count.asInteger();

    //if ( ( framesCount_ < surfaceCapabilities_.minImageCount ) ||
    //    ( framesCount_ > surfaceCapabilities_.maxImageCount ) ) {
    //  log::fatal(
    //      "vk::Swapchain === desired frame count not fit to available "
    //      "surface image count limits" );
    //}

    log::debug()(
        "vulkan swapchain surface capabilities image count "
        "set to "
        "{}",
        _framesCount );

    // Use instead of extent acuired from surface data.
    const auto [desiredWidth, desiredHeight] = viewportSize();

    // Resolve swapchain extent against surface capabilities.
    // If currentExtent is fixed (not UINT32_MAX) it must be used verbatim,
    // otherwise clamp the desired size to [minImageExtent, maxImageExtent].
    const auto& caps = surfaceCapabilities();

    auto swapExtent = VkExtent2D{ desiredWidth, desiredHeight };
    if ( caps.currentExtent.width != std::numeric_limits<uint32_t>::max() ) {
        swapExtent = caps.currentExtent;
    } else {
        swapExtent.width = std::clamp( desiredWidth, caps.minImageExtent.width, caps.maxImageExtent.width );
        swapExtent.height = std::clamp( desiredHeight, caps.minImageExtent.height, caps.maxImageExtent.height );
    }

    // Keep context size in sync with the real swapchain extent so
    // viewport/scissor/renderArea/depth image all match it.
    _width = swapExtent.width;
    _height = swapExtent.height;

    VkSwapchainCreateInfoKHR createInfo{
        //
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        .surface = surface(),
        // The implementation will either create the swapchain with at least
        // that many images, or it will fail to create the swapchain.
        .minImageCount = _framesCount,
        .imageFormat = surfaceFormat().format,
        .imageColorSpace = surfaceFormat().colorSpace,
        .imageExtent = swapExtent,
        .imageArrayLayers = 1,
        .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        .preTransform = surfaceCapabilities().currentTransform,
        .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
        .presentMode = presentMode(),
        .clipped = VK_TRUE,
        .oldSwapchain = VK_NULL_HANDLE,
    };

    // Choose image sharing mode for swapchain images. That useful if graphics queue
    // dont support present and we intendet to use differt queue to preset.
    std::array<uint32_t, 2> queueFamilyIndices = { graphicsFamilyQueueId(), presentSupportQueueId() };
    if ( graphicsFamilyQueueId() != presentSupportQueueId() ) {
        createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
        createInfo.queueFamilyIndexCount = 2;
        createInfo.pQueueFamilyIndices = queueFamilyIndices.data();
    } else {
        createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        createInfo.queueFamilyIndexCount = 0;
        createInfo.pQueueFamilyIndices = nullptr;
    }

    {
        const auto err = vkCreateSwapchainKHR( device(), &createInfo, nullptr, &_swapchain );
        if ( err != VK_SUCCESS ) {
            log::fatal()( "failed to create swapchain code {}\n!", string_VkResult( err ) );
        }
    }

    // Get swapchain images count. Sudden, this number is
    // equal to previously defined in VkSwapchainCreateInfoKHR.minImageCount (== framesCount_).
    // But we still try to get image count that way.
    {
        const auto err = vkGetSwapchainImagesKHR( device(), _swapchain, &_swapchainImageCount, nullptr );
        if ( err != VK_SUCCESS ) {
            log::fatal()( "failed to get swapchain images count with code {}\n!", string_VkResult( err ) );
        }
    }

    // Depth image
    _depthImage = std::make_shared<DepthImage>( this, swapExtent.width, swapExtent.height );
}

auto Context::makeFramesImages() -> void {
    // Acquire all swapchain images at one call
    std::vector<VkImage> swapChainImages;
    swapChainImages.resize( _framesCount );
    if ( const auto err = vkGetSwapchainImagesKHR( device(), _swapchain, &_framesCount, swapChainImages.data() );
         err != VK_SUCCESS ) {
        log::fatal()( "failed to get swapchain images with code {}\n!", string_VkResult( err ) );
    }

    // Create frame related vulkan entities - images and image views.
    for ( size_t i{ 0 }; i < _framesCount; ++i ) {
        // Frame image
        _frames[i]._image = swapChainImages[i];

        // Frame image view
        const auto subResRange = VkImageSubresourceRange{
            //
            .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = 0,
            .layerCount = 1,
        };

        const VkImageViewCreateInfo createInfo{
            //
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = swapChainImages[i],
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = surfaceFormat().format,
            .components = { VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
                            VK_COMPONENT_SWIZZLE_IDENTITY },
            .subresourceRange = subResRange,
        };

        if ( const auto err = vkCreateImageView( device(), &createInfo, nullptr, &_frames[i]._view );
             err != VK_SUCCESS ) {
            log::fatal()( "failed to create swapchain image views with code {}\n!", string_VkResult( err ) );
        }
    }
}

auto Context::makeFrames() -> void {
    // Reserve space for frames images render into
    _frames.resize( _framesCount );

    // Acquire swapchain images and create image views.
    makeFramesImages();

    // Create frame related vulkan entities - sync primitieves and command buffers.
    for ( size_t i{ 0 }; i < _framesCount; ++i ) {
        // Frame synchronization primitieves
        VkSemaphoreCreateInfo semaphoreInfo{
            //
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
            .pNext = nullptr,
            .flags = 0,
        };

        VkFenceCreateInfo fenceInfo{
            .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .pNext = nullptr, .flags = VK_FENCE_CREATE_SIGNALED_BIT };

        if ( vkCreateSemaphore( device(), &semaphoreInfo, nullptr, &_frames[i]._imageAvailableSemaphore ) !=
                 VK_SUCCESS ||
             vkCreateSemaphore( device(), &semaphoreInfo, nullptr, &_frames[i]._renderFinishedSemaphore ) !=
                 VK_SUCCESS ||
             vkCreateSemaphore( device(), &semaphoreInfo, nullptr, &_frames[i]._uploadFinishedSemaphore ) !=
                 VK_SUCCESS ||
             vkCreateFence( device(), &fenceInfo, nullptr, &_frames[i]._inFlightFence ) != VK_SUCCESS ) {
            log::fatal()( "failed to create semaphores!" );
        }

        const VkCommandBufferAllocateInfo allocInfo{
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            .commandPool = commandPool(),
            .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            .commandBufferCount = 1,
        };

        const auto err = vkAllocateCommandBuffers( device(), &allocInfo, &_frames[i]._cbPrimary );
        if ( err != VK_SUCCESS ) {
            log::fatal()( "failed to allocate command buffers with code {}!", string_VkResult( err ) );
        }

        const auto uploadErr = vkAllocateCommandBuffers( device(), &allocInfo, &_frames[i]._cbUpload );
        if ( uploadErr != VK_SUCCESS ) {
            log::fatal()( "failed to allocate command buffers with code {}!", string_VkResult( uploadErr ) );
        }
    }
}

auto Context::acquireImage( uint32_t frameId ) -> bool {
    const auto [iaSem, rfSem, ifFnc, cb] = getFrameSyncSet( frameId );

    // Wait for previous use of this frame slot to complete. Without this
    // iaSem may still have a pending wait operation. Fence is NOT reset
    // here: on acquire failure nothing is submitted this frame, and an
    // unsignaled fence would deadlock the next frame. Reset happens in
    // uploadCommandScope before the submit that re-signals the fence.
    std::array<VkFence, 1> fences = { ifFnc };

    vkWaitForFences( device(), fences.size(), fences.data(), VK_TRUE, UINT64_MAX );

    // May return VK_SUBOPTIMAL_KHR or even VK_ERROR_OUT_OF_DATE_KHR
    // if current surface properties are no longer matched
    // exactly or swap chain has become incompatible
    // with the surface and can no longer be used for rendering
    const auto res =
        vkAcquireNextImageKHR( device(), swapchain(), UINT64_MAX, iaSem, VK_NULL_HANDLE, &_acquiredImageIndex );

    if ( res == VK_ERROR_OUT_OF_DATE_KHR ) {
        // Nothing acquired, iaSem will never be signaled — caller must skip
        // the whole frame (no submit, no present).
        markSwapchainOutdated();
        return false;
    }

    if ( res == VK_SUBOPTIMAL_KHR ) {
        // Image acquired and must be presented, but recreate swapchain
        // at the next frame start.
        markSwapchainOutdated();
    }

    return true;
}

auto Context::recreateSwapchain( uint32_t width, uint32_t height ) -> bool {
    vkDeviceWaitIdle( device() );

    _vkSurface->updateCapabilities();

    if ( width == 0 || height == 0 ) {
        width = currentExtent().width;
        height = currentExtent().height;
    }

    if ( width == 0 || height == 0 ) {
        return false;
    }

    _width = width;
    _height = height;

    for ( auto i = uint32_t{ 0 }; i < _framesCount; i++ ) {
        vkDestroyImageView( device(), _frames[i]._view, nullptr );
    }

    _depthImage.reset();

    vkDestroySwapchainKHR( device(), _swapchain, nullptr );

    makeSwapchain();
    makeFramesImages();

    _swapchainOutdated.store( false );
    return true;
}

}  // namespace tire
