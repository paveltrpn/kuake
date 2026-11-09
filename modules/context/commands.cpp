
#include <print>

#include <coroutine>

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

#include "context.h"
#include "commandscope.h"
#include "log/log.h"
#include "depth_image.h"

namespace tire {

auto Context::blockingCommandScope() const -> CommandScope<BlockingScopeData> {
    VkCommandBufferUsageFlags usageFlags = {
        VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };

    const VkCommandBufferBeginInfo beginInfo{
        //
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = usageFlags,
        .pInheritanceInfo = nullptr,
    };

    std::array<VkFence, 1> fences = {
        _blockingCommandFence,
    };

    vkResetFences( device(), fences.size(), fences.data() );

    vkResetCommandBuffer( _blockingCommandBuffer, 0 );

    vkBeginCommandBuffer( _blockingCommandBuffer, &beginInfo );

    // ==============================================
    // Suspend and record commands from other places.
    // ==============================================

    co_yield _blockingCommandBuffer;

    // ==============================================
    // Resume, finish record command and submit.
    // ==============================================

    vkEndCommandBuffer( _blockingCommandBuffer );

    std::array<VkPipelineStageFlags, 0> waitStages{};

    std::array<VkSemaphore, 0> waitsems{};
    std::array<VkSemaphore, 0> sgnlsems{};
    std::array<VkCommandBuffer, 1> commands{
        //
        _blockingCommandBuffer,
    };

    const VkSubmitInfo submitInfo{
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .waitSemaphoreCount = waitsems.size(),
        .pWaitSemaphores = waitsems.data(),
        .pWaitDstStageMask = waitStages.data(),
        .commandBufferCount = static_cast<uint32_t>( commands.size() ),
        .pCommandBuffers = commands.data(),
        .signalSemaphoreCount = sgnlsems.size(),
        .pSignalSemaphores = sgnlsems.data(),
    };

    vkQueueSubmit( graphicsQueue(), 1, &submitInfo, _blockingCommandFence );

    vkWaitForFences( device(), fences.size(), fences.data(), VK_TRUE, UINT64_MAX );
}

auto Context::uploadCommandScope( uint32_t frameId ) -> CommandScope<AsyncScopeData> {
    const auto [iaSem, rfSem, ifFnc, cb] = getFrameSyncSet( frameId );

    // Fence was already waited in acquireImage() at frame start.
    // Reset it here — it is re-signaled by the render submit at frame end.
    std::array<VkFence, 1> fences = { ifFnc };

    vkResetFences( device(), fences.size(), fences.data() );

    const auto uploadCb = _frames[frameId]._cbUpload;

    vkResetCommandBuffer( uploadCb, 0 );

    const VkCommandBufferBeginInfo beginInfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
        .pInheritanceInfo = nullptr,
    };

    vkBeginCommandBuffer( uploadCb, &beginInfo );

    // ==============================================
    // Suspend and record commands from other places.
    // ==============================================

    co_yield std::tuple{ uploadCb, std::vector<VkSemaphore>{ _frames[frameId]._uploadFinishedSemaphore } };

    // ==============================================
    // Resume, finish record command and submit.
    // ==============================================

    vkEndCommandBuffer( uploadCb );

    std::array<VkSemaphore, 1> sgnlsems{ _frames[frameId]._uploadFinishedSemaphore };
    std::array<VkCommandBuffer, 1> commands{ uploadCb };

    const VkSubmitInfo submitInfo{
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .waitSemaphoreCount = 0,
        .pWaitSemaphores = nullptr,
        .pWaitDstStageMask = nullptr,
        .commandBufferCount = static_cast<uint32_t>( commands.size() ),
        .pCommandBuffers = commands.data(),
        .signalSemaphoreCount = static_cast<uint32_t>( sgnlsems.size() ),
        .pSignalSemaphores = sgnlsems.data(),
    };

    vkQueueSubmit( graphicsQueue(), 1, &submitInfo, VK_NULL_HANDLE );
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

auto Context::renderCommandScope( uint32_t frameId, VkSemaphore uploadFinishedSemaphore )
    -> CommandScope<BlockingScopeData> {
    const auto [iaSem, rfSem, ifFnc, cb] = getFrameSyncSet( frameId );

    vkResetCommandBuffer( cb, 0 );

    // Image acquired earlier by acquireImage() at frame start.
    const auto imageIndex = _acquiredImageIndex;

    const VkCommandBufferBeginInfo beginInfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = 0, .pInheritanceInfo = nullptr };

    vkBeginCommandBuffer( cb, &beginInfo );

    const VkImageMemoryBarrier toAttachment{
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = 0,
        .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = _frames[imageIndex]._image,
        .subresourceRange = { .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                              .baseMipLevel = 0,
                              .levelCount = 1,
                              .baseArrayLayer = 0,
                              .layerCount = 1 },
    };
    vkCmdPipelineBarrier( cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0,
                          nullptr, 0, nullptr, 1, &toAttachment );

    const auto [viewportWidth, viewportHeight] = viewportSize();

    VkClearValue clearColor = { .color = { 0.0f, 0.0f, 0.0f, 1.0f } };

    // Dynamic render.
    VkRenderingAttachmentInfoKHR colorAttachmentInfo{ .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR,
                                                      .imageView = _frames[imageIndex]._view,
                                                      .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                                      .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                                                      .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
                                                      .clearValue = clearColor };

    VkClearValue clearDepth = { .depthStencil = { 1.0f, 0 } };

    auto depthAttachmentInfo =
        VkRenderingAttachmentInfoKHR{ .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR,
                                      .imageView = _depthImage->view(),
                                      .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                                      .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                                      .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                                      .clearValue = clearDepth };

    auto renderingInfo = VkRenderingInfoKHR{ .sType = VK_STRUCTURE_TYPE_RENDERING_INFO_KHR,
                                             .renderArea = { { 0, 0 }, { viewportWidth, viewportHeight } },
                                             .layerCount = 1,
                                             .colorAttachmentCount = 1,
                                             .pColorAttachments = &colorAttachmentInfo,
                                             .pDepthAttachment = &depthAttachmentInfo };

    vkCmdBeginRendering( cb, &renderingInfo );

    // Dynamic viewport. No performance penalty.
    // Take out work from pipeline creation.
    // NOTE: Define negative viewport size to use same projection matrix as
    // for OpenGL pipeline.
    const VkViewport viewport{
        .x = 0.0f,
        .y = static_cast<float>( viewportHeight ),
        .width = static_cast<float>( viewportWidth ),
        .height = -static_cast<float>( viewportHeight ),
        .minDepth = 0.0f,
        .maxDepth = 1.0f,
    };
    // const VkViewport viewport{ .x = 0.0f,
    //    .y = 0.0f,
    //    .width = static_cast<float>( width ),
    //    .height = static_cast<float>( height ),
    //    .minDepth = 0.0f,
    //                         .maxDepth = 1.0f };
    vkCmdSetViewport( cb, 0, 1, &viewport );

    const VkRect2D scissor{ { .x = 0, .y = 0 }, { .width = viewportWidth, .height = viewportHeight } };
    vkCmdSetScissor( cb, 0, 1, &scissor );

    // ==============================================
    // Suspend and record commands from other places.
    // ==============================================

    co_yield cb;

    // ==============================================
    // Resume, finish record command and submit.
    // ==============================================

    vkCmdEndRendering( cb );

    const VkImageMemoryBarrier toPresent{
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
        .dstAccessMask = 0,
        .oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = _frames[imageIndex]._image,
        .subresourceRange = { .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                              .baseMipLevel = 0,
                              .levelCount = 1,
                              .baseArrayLayer = 0,
                              .layerCount = 1 },
    };
    vkCmdPipelineBarrier( cb, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0,
                          nullptr, 0, nullptr, 1, &toPresent );

    vkEndCommandBuffer( cb );

    std::array<VkPipelineStageFlags, 2> waitStages = { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                                       VK_PIPELINE_STAGE_VERTEX_INPUT_BIT };
    std::array<VkSemaphore, 2> waitsems{ iaSem, uploadFinishedSemaphore };
    std::array<VkSemaphore, 1> sgnlsems{ rfSem };
    std::array<VkCommandBuffer, 1> commands{ cb };

    const VkSubmitInfo submitInfo{
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .waitSemaphoreCount = static_cast<uint32_t>( waitsems.size() ),
        .pWaitSemaphores = waitsems.data(),
        .pWaitDstStageMask = waitStages.data(),
        .commandBufferCount = static_cast<uint32_t>( commands.size() ),
        .pCommandBuffers = commands.data(),
        .signalSemaphoreCount = static_cast<uint32_t>( sgnlsems.size() ),
        .pSignalSemaphores = sgnlsems.data(),
    };

    vkQueueSubmit( graphicsQueue(), static_cast<uint32_t>( commands.size() ), &submitInfo, ifFnc );

    std::array<VkSwapchainKHR, 1> swapChains = { _swapchain };
    std::array<VkSemaphore, 1> signalSemaphores = { rfSem };
    std::array<uint32_t, 1> imageIds = { imageIndex };

    const VkPresentInfoKHR presentInfo{
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .pNext = nullptr,
        .waitSemaphoreCount = static_cast<uint32_t>( signalSemaphores.size() ),
        .pWaitSemaphores = signalSemaphores.data(),
        .swapchainCount = static_cast<uint32_t>( swapChains.size() ),
        .pSwapchains = swapChains.data(),
        .pImageIndices = imageIds.data(),
        .pResults = nullptr,
    };

    // May return VK_SUBOPTIMAL_KHR or even VK_ERROR_OUT_OF_DATE_KHR
    // if current surface properties are no longer matched
    // exactly or swap chain has become incompatible
    // with the surface and can no longer be used for rendering
    if ( const auto res = vkQueuePresentKHR( presentQueue(), &presentInfo ); res != VK_SUCCESS ) {
        log::warning()( "queue present result {}, is it normal?", string_VkResult( res ) );
        if ( res == VK_ERROR_OUT_OF_DATE_KHR || res == VK_SUBOPTIMAL_KHR ) {
            markSwapchainOutdated();
        }
    }
}

}  // namespace tire
