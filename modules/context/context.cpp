module;

#include <atomic>
#include <mutex>
#include <memory>
#include <vector>
#include <array>
#include <optional>
#include <tuple>
#include <stdexcept>

#define SURFACE_X11
// #define SURFACE_WAYLAND

#ifdef SURFACE_X11
#define VK_USE_PLATFORM_XLIB_KHR
#elifdef SURFACE_WAYLAND
#define VK_USE_PLATFORM_WAYLAND_KHR
#endif

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_core.h>
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

#ifdef SURFACE_X11
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#elifdef SURFACE_WAYLAND
#include <wayland-client.h>
#endif

export module context : context;

import : vkinstance;
import : device;
import : surface;
import : allocator;
import : presentation;
import : contextpools;
import : commandscope;

import config;
import log;
import image;

namespace tire {

export struct DepthImage;

export struct Context final {
    Context( const Context& other ) = delete;
    Context( Context&& other ) = delete;

    auto operator=( const Context& other ) -> Context& = delete;
    auto operator=( Context&& other ) -> Context& = delete;

    static void init( uint32_t width, uint32_t height, Display* display, Window window );
    [[nodiscard]]
    static auto instance() -> Context&;

    [[nodiscard]]
    auto vkInstance() const -> VkInstance {
        //
        return _vkInstance->get();
    }

    [[nodiscard]]
    auto surface() const -> VkSurfaceKHR {
        //
        return _vkSurface->get();
    }

    [[nodiscard]] auto device() const -> VkDevice {
        //
        return _vkDevice->get();
    }

    [[nodiscard]] auto swapchain() const -> VkSwapchainKHR {
        //
        return _swapchain;
    }

    [[nodiscard]] auto surfaceFormat() const -> const VkSurfaceFormatKHR& {
        //
        return _vkSurface->surfaceFormat();
    };

    [[nodiscard]] auto graphicsQueue() const -> VkQueue {
        //
        return _vkDevice->graphicsQueue();
    }

    [[nodiscard]] auto presentQueue() const -> VkQueue {
        //
        return _vkDevice->presentQueue();
    }

    [[nodiscard]] auto graphicsFamilyQueueId() const -> uint32_t {
        //
        return _vkDevice->graphicsFamilyQueueId();
    }

    [[nodiscard]] auto presentSupportQueueId() const -> uint32_t {
        //
        return _vkDevice->presentSupportQueueId();
    }

    [[nodiscard]] auto physicalDevice() const -> VkPhysicalDevice {
        //
        return _vkDevice->physicalDevice();
    }

    [[nodiscard]] auto currentExtent() const -> const VkExtent2D& {
        //
        return _vkSurface->currentExtent();
    };

    [[nodiscard]] auto viewportSize() -> std::tuple<uint32_t, uint32_t> const {
        //
        return { _width, _height };
    }

    [[nodiscard]] auto presentMode() const -> VkPresentModeKHR {
        //
        return _vkSurface->presentMode();
    }

    [[nodiscard]]
    auto surfaceCapabilities() const -> const VkSurfaceCapabilitiesKHR& {
        //
        return _vkSurface->surfaceCapabilities();
    }

    [[nodiscard]] auto memoryRequirements( uint32_t typeFilter, VkMemoryPropertyFlags properties ) const
        -> std::optional<uint32_t>;

    [[nodiscard]] auto findSupportedFormat( const std::vector<VkFormat>& candidates, VkImageTiling tiling,
                                            VkFormatFeatureFlags features ) const -> std::optional<VkFormat>;

    [[nodiscard]] auto allocator() const -> VmaAllocator {
        //
        return _allocator->get();
    }

    [[nodiscard]] auto getFrameSyncSet( size_t id ) -> std::tuple<VkSemaphore, VkSemaphore, VkFence, VkCommandBuffer> {
        return { _frames[id]._imageAvailableSemaphore, _frames[id]._renderFinishedSemaphore, _frames[id]._inFlightFence,
                 _frames[id]._cbPrimary };
    }

    auto renderCommandBegin( uint32_t frameId ) -> void;
    auto renderCommandEnd( uint32_t frameId ) -> void;

    // Acquire next swapchain image for frameId.
    // Returns false on VK_ERROR_OUT_OF_DATE_KHR — nothing was acquired,
    // the whole frame must be skipped. VK_SUBOPTIMAL_KHR counts as success
    // (image is acquired and must be presented) but marks swapchain outdated.
    auto acquireImage( uint32_t frameId ) -> bool;

    [[nodiscard]] auto getDrawCommandBuffer( size_t id ) const -> VkCommandBuffer {
        //
        return _frames[id]._cbPrimary;
    }

    [[nodiscard]] auto framesCount() const -> uint32_t {
        //
        return _framesCount;
    };

    [[nodiscard]] auto commandPool() const -> VkCommandPool {
        //
        return _contextPools->commandPool();
    };

    [[nodiscard]] auto descriptorPool() const -> VkDescriptorPool {
        //
        return _contextPools->descriptorPool();
    };

    [[nodiscard]] auto uploadCommandScope( uint32_t frameId ) -> CommandScope<AsyncScopeData>;
    [[nodiscard]] auto renderCommandScope( uint32_t frameId, VkSemaphore uploadFinishedSemaphore )
        -> CommandScope<BlockingScopeData>;
    [[nodiscard]] auto blockingCommandScope() const -> CommandScope<BlockingScopeData>;

    // Recreate swapchain and swapchain-dependent resources.
    // width/height == 0 means: re-query surface capabilities and use currentExtent.
    // Returns false if the target extent is zero (minimized) — nothing recreated.
    auto recreateSwapchain( uint32_t width = 0, uint32_t height = 0 ) -> bool;

    [[nodiscard]] auto swapchainOutdated() const -> bool {
        //
        return _swapchainOutdated.load();
    }

    auto markSwapchainOutdated() -> void {
        //
        _swapchainOutdated.store( true );
    }

    // Destroy all Vulkan context here.
    auto releaseContext() -> void;

private:
#ifdef SURFACE_X11
    Context( uint32_t width, uint32_t height, Display* display, Window window );
#elifdef SURFACE_WAYLAND
    Context( uint32_t width, uint32_t height, wl_display* display, wl_surface* surface );
#endif

    ~Context() = default;

    inline static std::atomic<Context*> _instance{ nullptr };
    inline static std::once_flag _initFlag;
    inline static bool _initSuccess{ false };

private:
    struct Frame final {
        VkImage _image{};
        VkImageView _view{};
        VkSemaphore _imageAvailableSemaphore{};
        VkSemaphore _renderFinishedSemaphore{};
        VkSemaphore _uploadFinishedSemaphore{};
        VkFence _inFlightFence{};
        VkCommandBuffer _cbPrimary{ VK_NULL_HANDLE };
        VkCommandBuffer _cbSecondary{ VK_NULL_HANDLE };
        VkCommandBuffer _cbUpload{ VK_NULL_HANDLE };
    };

private:
    auto makeSwapchain() -> void;
    auto makeFrames() -> void;
    auto makeFramesImages() -> void;

    auto initBlockingCommandBuffer() -> void;

protected:
    std::unique_ptr<VKInstance> _vkInstance{};
    std::unique_ptr<VKDevice> _vkDevice{};
    std::unique_ptr<VKSurface> _vkSurface{};
    std::unique_ptr<VMAllocator> _allocator{};
    std::unique_ptr<Presentation> _presentation{};
    std::unique_ptr<ContextPools> _contextPools{};

    // Swapchain
    VkSwapchainKHR _swapchain{ VK_NULL_HANDLE };
    uint32_t _framesCount{};
    uint32_t _swapchainImageCount{};
    std::vector<Frame> _frames{};
    std::shared_ptr<DepthImage> _depthImage;

    uint32_t _acquiredImageIndex{};

    uint32_t _width{};
    uint32_t _height{};

    std::atomic<bool> _swapchainOutdated{ false };

    // Reusable command buffer with fence.
    VkFence _blockingCommandFence{};
    VkCommandBuffer _blockingCommandBuffer{};
};

void Context::init( uint32_t width, uint32_t height, Display* display, Window window ) {
    if ( _initSuccess ) {
        log::error()( "Warning: Singleton already initialized. Ignoring new arguments." );
    }

    std::call_once( _initFlag, [&]() -> void {
        // We deliberately use 'new' and do not delete.
        // This is intentional. It solves the Static Destruction Order Fiasco.
        // If your Singleton is destroyed during program shutdown, and another static
        // object's destructor tries to use it, your program crashes. By leaking
        // the pointer, the Singleton survives past the end of the program, and the OS automatically
        // reclaims the memory when the process exits anyway.
        _instance.store( new Context( width, height, display, window ) );
        _initSuccess = true;
    } );
}

auto Context::instance() -> Context& {
    // memory_order_acquire ensures we see the fully constructed object
    Context* ptr = _instance.load();

    if ( !ptr ) {
        throw std::logic_error( "Singleton must be initialized via init() before calling getInstance()." );
    }
    return *ptr;
}

#ifdef SURFACE_X11
Context::Context( uint32_t width, uint32_t height, Display* display, Window window )
    : _width{ width }
    , _height{ height } {
    //
    _vkInstance = std::make_unique<VKInstance>();
    _vkDevice = std::make_unique<VKDevice>( _vkInstance.get() );
    _vkSurface = std::make_unique<VKSurfaceXLib>( _vkInstance.get(), _vkDevice.get(), width, height, display, window );
    _allocator = std::make_unique<VMAllocator>( _vkInstance.get(), _vkDevice.get() );
    _presentation = std::make_unique<Presentation>( _vkInstance.get(), _vkDevice.get() );
    _contextPools = std::make_unique<ContextPools>( _vkInstance.get(), _vkDevice.get() );

    initBlockingCommandBuffer();
    makeSwapchain();
    makeFrames();

    // const auto colorString = tire::Config::instance().get<std::string>( "background_color" );
    // const auto backgroundColor = Colorf( colorString );
}
#elifdef SURFACE_WAYLAND
Context::Context( uint32_t width, uint32_t height, wl_display* display, wl_surface* surface )
    : width_{ width }
    , height_{ height } {
    //
    makeInstance( "VK_KHR_wayland_surface" );
    makeWaylandSurface( display, surface );
    initRest();
}
#endif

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

auto Context::releaseContext() -> void {
    log::info()( "Release vulkan context..." );

    vkDestroyFence( device(), _blockingCommandFence, nullptr );

    for ( auto i = uint32_t{ 0 }; i < _framesCount; i++ ) {
        vkDestroySemaphore( device(), _frames[i]._imageAvailableSemaphore, nullptr );
        vkDestroySemaphore( device(), _frames[i]._renderFinishedSemaphore, nullptr );
        vkDestroySemaphore( device(), _frames[i]._uploadFinishedSemaphore, nullptr );
        vkDestroyFence( device(), _frames[i]._inFlightFence, nullptr );
        vkDestroyImageView( device(), _frames[i]._view, nullptr );
    }

    _depthImage.reset();

    vkDestroySwapchainKHR( device(), _swapchain, nullptr );

    _contextPools.reset();

    _presentation.reset();
    _allocator.reset();
    _vkSurface.reset();
    _vkDevice.reset();
    _vkInstance.reset();
};

}  // namespace tire
