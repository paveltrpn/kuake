
module;

#include <algorithm>
#include <optional>
#include <set>
#include <ranges>
#include <string>
#include <vector>

#define VK_USE_PLATFORM_XLIB_KHR
#include <vulkan/vulkan.h>
#include <vulkan/vk_enum_string_helper.h>

export module context : device;

import : vkinstance;
import engcontrol;
import log;

namespace tire {

export struct VKDevice final {
    VKDevice( const VKInstance* instance );

    VKDevice( const VKDevice& other ) = delete;
    VKDevice( VKDevice&& other ) = delete;

    auto operator=( const VKDevice& other ) -> VKDevice& = delete;
    auto operator=( VKDevice&& other ) -> VKDevice& = delete;

    ~VKDevice();

    [[nodiscard]]
    auto get() const -> VkDevice {
        //
        return device_;
    }

    [[nodiscard]]
    auto presentQueue() const -> VkQueue {
        //
        return presentQueue_;
    }

    [[nodiscard]]
    auto graphicsQueue() const -> VkQueue {
        //
        return graphicsQueue_;
    }

    [[nodiscard]]
    auto physicalDevice() const -> VkPhysicalDevice {
        //
        return physicalDevice_;
    }

    [[nodiscard]]
    auto graphicsFamilyQueueId() const -> uint32_t {
        //
        return graphicsFamilyQueueId_;
    }

    [[nodiscard]]
    auto presentSupportQueueId() const -> uint32_t {
        //
        return presentSupportQueueId_;
    }

private:
    struct PhysicalDevice final {
        VkPhysicalDevice device{ VK_NULL_HANDLE };
        VkPhysicalDeviceProperties properties{};
        VkPhysicalDeviceFeatures features{};
        std::vector<VkExtensionProperties> extensions{};
        std::vector<VkQueueFamilyProperties> queueFamilyProperties{};
    };

private:
    auto collectPhysicalDevices() -> void;
    auto pickDevice( const std::vector<PhysicalDevice>& physDevList ) -> std::optional<int>;
    auto createDevice() -> void;

private:
    const VKInstance* instance_{};

    std::vector<PhysicalDevice> _physicalDevices{};
    uint32_t _pickedPhysicalDeviceId{ UINT32_MAX };
    uint32_t presentSupportQueueId_{ UINT32_MAX };
    VkQueue presentQueue_{ VK_NULL_HANDLE };
    VkPhysicalDevice physicalDevice_{};
    // The logical device itself.
    VkDevice device_{ VK_NULL_HANDLE };

    VkQueue graphicsQueue_{ VK_NULL_HANDLE };
    uint32_t graphicsFamilyQueueId_{ UINT32_MAX };
};

VKDevice::VKDevice( const VKInstance* instance )
    : instance_{ instance } {
    collectPhysicalDevices();
    createDevice();
}

VKDevice::~VKDevice() {
    vkDestroyDevice( device_, nullptr );
}

void VKDevice::collectPhysicalDevices() {
    uint32_t devCount{};

    // Enumerate physical devices
    if ( const auto err = vkEnumeratePhysicalDevices( instance_->get(), &devCount, nullptr ); err != VK_SUCCESS ) {
        log::fatal( "can't enumerate physical devices with code: {}", string_VkResult( err ) );
    }

    if ( devCount == 0 ) {
        log::fatal( "no vulkan physical devices in system" );
    }

    std::vector<VkPhysicalDevice> physicalDevices{};
    physicalDevices.resize( devCount );

    // Get physical devices
    {
        const auto err = vkEnumeratePhysicalDevices( instance_->get(), &devCount, physicalDevices.data() );
        if ( err != VK_SUCCESS ) {
            log::fatal( "can't acquire physical devices with code: {}", string_VkResult( err ) );
        }
    }

    // Get physical device info for each device
    log::info( "collect physical device info..." );
    for ( const auto device : physicalDevices ) {
        // Collect physical devices and its properties

        VkPhysicalDeviceProperties devProps;
        vkGetPhysicalDeviceProperties( device, &devProps );
        log::info( "device name: {}", devProps.deviceName );

        VkPhysicalDeviceFeatures devFeatures;
        vkGetPhysicalDeviceFeatures( device, &devFeatures );

        // Collect physical device queue families properies
        uint32_t queueFamilyCount{};
        vkGetPhysicalDeviceQueueFamilyProperties( device, &queueFamilyCount, nullptr );

        std::vector<VkQueueFamilyProperties> qfp{};
        qfp.resize( queueFamilyCount );
        vkGetPhysicalDeviceQueueFamilyProperties( device, &queueFamilyCount, qfp.data() );
        log::debug( "device queue family count: {}", queueFamilyCount );

        // Collect physical device extensions info
        uint32_t extensionCount{};
        if ( const auto err = vkEnumerateDeviceExtensionProperties( device, nullptr, &extensionCount, nullptr );
             err != VK_SUCCESS ) {
            log::fatal(
                "can't enumerate physical device extensions "
                "with code: {}\n",
                string_VkResult( err ) );
        }

        std::vector<VkExtensionProperties> availableExtensions;
        availableExtensions.resize( extensionCount );

        if ( const auto err =
                 vkEnumerateDeviceExtensionProperties( device, nullptr, &extensionCount, availableExtensions.data() );
             err != VK_SUCCESS ) {
            log::fatal(
                "can't acquire physical device extensions "
                "with code: {}",
                string_VkResult( err ) );
        }

        // Store physical device in list
        _physicalDevices.emplace_back( PhysicalDevice{ .device = device,
                                                       .properties = devProps,
                                                       .features = devFeatures,
                                                       .extensions = availableExtensions,
                                                       .queueFamilyProperties = qfp } );
    }
}

auto VKDevice::pickDevice( const std::vector<PhysicalDevice>& physDevList ) -> std::optional<int> {
    // Check which devices available on machine.
    int discreetGpuId{ -1 };
    int integratedGpuId{ -1 };
    int otherGpuId{ -1 };
    int virtualGpuId{ -1 };
    int cpuGpuId{ -1 };
    for ( auto i{ 0 }; const auto& physicalDevice : _physicalDevices ) {
        const auto& deviceProps = physicalDevice.properties;
        switch ( physicalDevice.properties.deviceType ) {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: {
                discreetGpuId = i;
                break;
            }
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: {
                integratedGpuId = i;
                break;
            }
            case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: {
                virtualGpuId = i;
                break;
            }
            case VK_PHYSICAL_DEVICE_TYPE_CPU: {
                cpuGpuId = i;
                break;
            }
            case VK_PHYSICAL_DEVICE_TYPE_OTHER: {
                otherGpuId = i;
                break;
            }
            default: {
                break;
            }
        }
        ++i;
    }

    // First try to pick discreete GPU.
    if ( discreetGpuId != -1 ) {
        return discreetGpuId;
    } else if ( integratedGpuId != -1 ) {
        return integratedGpuId;
    } else if ( cpuGpuId != -1 ) {
        return cpuGpuId;
    }

    return std::nullopt;
}

auto VKDevice::createDevice() -> void {
    {
        const auto d = pickDevice( _physicalDevices );
        if ( !d ) {
            log::fatal( "no suitable vulkan devices found!" );
        } else {
            _pickedPhysicalDeviceId = d.value();
        }
    }

    // Base class member.
    physicalDevice_ = _physicalDevices[_pickedPhysicalDeviceId].device;

    log::info( "pick {}", _physicalDevices[_pickedPhysicalDeviceId].properties.deviceName );

    // Choose queue family with VK_QUEUE_GRAPHICS_BIT.
    // The good news is that
    // any queue family with VK_QUEUE_GRAPHICS_BIT or VK_QUEUE_COMPUTE_BIT ca-
    // pabilities already implicitly support VK_QUEUE_TRANSFER_BIT operations.
    for ( auto i{ 0 }; const auto& queueFamily : _physicalDevices[_pickedPhysicalDeviceId].queueFamilyProperties ) {
        if ( queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT ) {
            graphicsFamilyQueueId_ = i;
            break;
        }
        ++i;
    }

    if ( graphicsFamilyQueueId_ == UINT32_MAX ) {
        log::fatal(
            "failed to get device with queue family that "
            "VK_QUEUE_GRAPHICS_BIT" );
    }

    // NOTE: just an assumption!
    presentSupportQueueId_ = graphicsFamilyQueueId_;

    log::debug( "graphics family: {}", graphicsFamilyQueueId_ );
    log::debug( "present family: {}", presentSupportQueueId_ );

    std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
    const std::set<uint32_t> uniqueQueueFamilies = { graphicsFamilyQueueId_, presentSupportQueueId_ };

    const float queuePriority{ 1.0f };
    for ( const uint32_t queueFamily : uniqueQueueFamilies ) {
        VkDeviceQueueCreateInfo queueCreateInfo{ .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                                                 .queueFamilyIndex = queueFamily,
                                                 .queueCount = 1,
                                                 .pQueuePriorities = &queuePriority };
        queueCreateInfos.push_back( queueCreateInfo );
    }

    std::vector<const char*> desiredExtensionsList{};

    auto loadBaseExt = [&desiredExtensionsList]() -> void {
        auto ext = std::vector<const char*>{
            VK_KHR_SWAPCHAIN_EXTENSION_NAME,
            VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME,
            VK_KHR_SPIRV_1_4_EXTENSION_NAME,
            VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME,
            VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME,
        };
        std::ranges::for_each(
            ext, [&desiredExtensionsList]( auto e ) -> void { desiredExtensionsList.emplace_back( e ); } );
    };

    auto loadRTExt = [&desiredExtensionsList]( bool use ) -> void {
        if ( use ) {
            auto ext = std::vector<const char*>{ VK_KHR_RAY_QUERY_EXTENSION_NAME,
                                                 VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME,
                                                 VK_KHR_RAY_TRACING_POSITION_FETCH_EXTENSION_NAME,
                                                 VK_KHR_RAY_TRACING_MAINTENANCE_1_EXTENSION_NAME,
                                                 VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME,
                                                 VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME,
                                                 VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME,
                                                 VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME,
                                                 VK_KHR_SHADER_FLOAT_CONTROLS_2_EXTENSION_NAME };
            std::ranges::for_each(
                ext, [&desiredExtensionsList]( auto e ) -> void { desiredExtensionsList.emplace_back( e ); } );
        }
    };

    loadBaseExt();

    loadRTExt( EngControl::cvar()->_vk_raytracing.asBoolean() );

    // The base and RT loaders may both list the same extension name, skip
    // duplicates before the name list reaches vkCreateDevice.
    auto uniqueExtensionsList = std::vector<const char*>{};

    for ( const auto* extension : desiredExtensionsList ) {
        const auto alreadyListed =
            std::ranges::find( uniqueExtensionsList, extension ) != uniqueExtensionsList.end();

        if ( !alreadyListed ) {
            uniqueExtensionsList.emplace_back( extension );
        }
    }

    desiredExtensionsList = std::move( uniqueExtensionsList );

    // If the physical device exposes VK_KHR_portability_subset (portability
    // platforms, e.g. MoltenVK), the spec requires it to be enabled.
    // NOTE: VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME macro is gated behind
    // VK_ENABLE_BETA_EXTENSIONS in vulkan_beta.h, so use a string literal.
    const std::string portabilitySubsetExtName{ "VK_KHR_portability_subset" };
    const auto& availableExtensions = _physicalDevices[_pickedPhysicalDeviceId].extensions;
    for ( const auto& extension : availableExtensions ) {
        if ( std::string{ extension.extensionName } == portabilitySubsetExtName ) {
            desiredExtensionsList.emplace_back( portabilitySubsetExtName.c_str() );
            log::debug( "enable {}", portabilitySubsetExtName );
            break;
        }
    }

    // Enable device features.
    //
    // Sync 2 feature.
    auto sync2Features = VkPhysicalDeviceSynchronization2Features{
        //
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES,
        .pNext = nullptr,
        .synchronization2 = VK_TRUE,
    };

    // Descriptor indexing (bindless rendering) feature.
    auto descriptorIndexingFeatures = VkPhysicalDeviceDescriptorIndexingFeatures{
        //
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES,
        .pNext = &sync2Features,
        .shaderInputAttachmentArrayDynamicIndexing = VK_TRUE,
        .shaderUniformTexelBufferArrayDynamicIndexing = VK_TRUE,
        .shaderStorageTexelBufferArrayDynamicIndexing = VK_TRUE,
        .shaderUniformBufferArrayNonUniformIndexing = VK_TRUE,
        .shaderSampledImageArrayNonUniformIndexing = VK_TRUE,
        .shaderStorageBufferArrayNonUniformIndexing = VK_TRUE,
        .shaderStorageImageArrayNonUniformIndexing = VK_TRUE,
        .shaderInputAttachmentArrayNonUniformIndexing = VK_TRUE,
        .shaderUniformTexelBufferArrayNonUniformIndexing = VK_TRUE,
        .shaderStorageTexelBufferArrayNonUniformIndexing = VK_TRUE,
        .descriptorBindingUniformBufferUpdateAfterBind = VK_TRUE,
        .descriptorBindingSampledImageUpdateAfterBind = VK_TRUE,
        .descriptorBindingStorageImageUpdateAfterBind = VK_TRUE,
        .descriptorBindingStorageBufferUpdateAfterBind = VK_TRUE,
        .descriptorBindingUniformTexelBufferUpdateAfterBind = VK_TRUE,
        .descriptorBindingStorageTexelBufferUpdateAfterBind = VK_TRUE,
        .descriptorBindingUpdateUnusedWhilePending = VK_TRUE,
        .descriptorBindingPartiallyBound = VK_TRUE,
        .descriptorBindingVariableDescriptorCount = VK_TRUE,
        .runtimeDescriptorArray = VK_TRUE,
    };

    // Dynamic rendering feature.
    auto dynamicRenderingFeatures = VkPhysicalDeviceDynamicRenderingFeaturesKHR{
        //
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES_KHR,
        .pNext = &descriptorIndexingFeatures,
        .dynamicRendering = VK_TRUE };

    auto features2 = VkPhysicalDeviceFeatures2{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
                                                .pNext = &dynamicRenderingFeatures };

    vkGetPhysicalDeviceFeatures2( _physicalDevices[_pickedPhysicalDeviceId].device, &features2 );

    // Basic features.
    auto enabledFeatures = VkPhysicalDeviceFeatures{
        .depthClamp = VK_TRUE,
        .fillModeNonSolid = VK_TRUE,
        .samplerAnisotropy = VK_TRUE,
    };

    auto deviceCreateInfo = VkDeviceCreateInfo{
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .pNext = &dynamicRenderingFeatures,
        .queueCreateInfoCount = static_cast<uint32_t>( queueCreateInfos.size() ),
        .pQueueCreateInfos = queueCreateInfos.data(),
        .enabledExtensionCount = static_cast<uint32_t>( desiredExtensionsList.size() ),
        .ppEnabledExtensionNames = desiredExtensionsList.data(),
        .pEnabledFeatures = &enabledFeatures,
    };

    // Create a logical device
    if ( const auto err = vkCreateDevice( physicalDevice_, &deviceCreateInfo, nullptr, &device_ ); err != VK_SUCCESS ) {
        log::fatal( "failed to create logical device with code {}!\n", string_VkResult( err ) );
    }

    // Graphic and present queue id
    vkGetDeviceQueue( device_, graphicsFamilyQueueId_, 0, &graphicsQueue_ );
    vkGetDeviceQueue( device_, presentSupportQueueId_, 0, &presentQueue_ );
}

}  // namespace tire
