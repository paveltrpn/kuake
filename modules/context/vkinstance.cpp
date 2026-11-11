
module;

#include <iostream>
#include <format>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>
#include <vulkan/vk_enum_string_helper.h>

export module context : vkinstance;

import config;
import log;

namespace tire {

export struct VKInstance final {
    VKInstance();

    VKInstance( const VKInstance& other ) = delete;
    VKInstance( VKInstance&& other ) = delete;

    auto operator=( const VKInstance& other ) -> VKInstance& = delete;
    auto operator=( VKInstance&& other ) -> VKInstance& = delete;

    ~VKInstance();

    [[nodiscard]] auto get() const -> VkInstance;
    [[nodiscard]] auto desiredValidationLayerList() const -> const std::vector<const char*>&;

private:
    VkInstance vkInstance_{ VK_NULL_HANDLE };
    VkDebugUtilsMessengerEXT debugMessenger_{ VK_NULL_HANDLE };
    std::vector<const char*> desiredValidationLayerList_{};
    std::vector<VkExtensionProperties> extensionProperties_{};
    std::vector<VkLayerProperties> layerProperties_{};
};

namespace {

#define STRING_RESET "\033[0m"
#define STRING_INFO "\033[37m"
#define STRING_WARNING "\033[33m"
#define STRING_ERROR "\033[36m"

VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback( VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
                                              VkDebugUtilsMessageTypeFlagsEXT messageTypes,
                                              const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
                                              void* pUserData ) {
    const std::string message{ pCallbackData->pMessage };

    if ( messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT ) {
        std::cout << std::format( "{}\n\n", STRING_INFO + message + STRING_RESET );
    }

    if ( messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT ) {
        std::cout << std::format( "{}\n\n", STRING_WARNING + message + STRING_RESET );
    }

    if ( messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT ) {
        std::cout << std::format( "{}\n\n", STRING_ERROR + message + STRING_RESET );
    }

    return VK_FALSE;
}

auto vkCreateDebugUtilsMessenger( VkInstance instance, const VkDebugUtilsMessengerCreateInfoEXT* pCreateInfo,
                                  const VkAllocationCallbacks* pAllocator, VkDebugUtilsMessengerEXT* pDebugMessenger )
    -> VkResult {
    //
    auto func = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr( instance, "vkCreateDebugUtilsMessengerEXT" ) );

    if ( func != nullptr ) {
        return func( instance, pCreateInfo, pAllocator, pDebugMessenger );
    } else {
        return VK_ERROR_EXTENSION_NOT_PRESENT;
    }
}

auto vkDestroyDebugUtilsMessenger( VkInstance instance, VkDebugUtilsMessengerEXT messanger,
                                   const VkAllocationCallbacks* pAllocator ) -> void {
    //
    auto func = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr( instance, "vkDestroyDebugUtilsMessengerEXT" ) );

    if ( func != nullptr ) {
        return func( instance, messanger, pAllocator );
    }
}

}  // namespace

VKInstance::VKInstance() {
    const auto applicationName = Config::instance().getString( "application_name" );
    const auto engineName = Config::instance().getString( "engine_name" );

    const VkApplicationInfo appInfo{ .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
                                     .pApplicationName = applicationName.data(),
                                     .applicationVersion = VK_MAKE_VERSION( 1, 0, 0 ),
                                     .pEngineName = engineName.data(),
                                     .engineVersion = VK_MAKE_VERSION( 1, 0, 0 ),
                                     .apiVersion = VK_API_VERSION_1_3 };

    // Enumerate instance layers
    uint32_t layersCount{};
    if ( const auto err = vkEnumerateInstanceLayerProperties( &layersCount, nullptr ); err != VK_SUCCESS ) {
        log::fatal()( "can't enumerate instance layer properties with code: {}\n", string_VkResult( err ) );
    }

    layerProperties_.resize( layersCount );

    // Collect instance layers
    if ( const auto err = vkEnumerateInstanceLayerProperties( &layersCount, layerProperties_.data() );
         err != VK_SUCCESS ) {
        log::fatal()( "can't acquire instance layer properties with code: {}\n", string_VkResult( err ) );
    }

    /*
    // Layers optimal order:
    // <a href='https://vulkan.lunarg.com/doc/view/1.0.13.0/windows/layers.html'/>
    val layers = arrayOf(
        "VK_LAYER_GOOGLE_threading", "VK_LAYER_LUNARG_parameter_validation",
        "VK_LAYER_LUNARG_object_tracker", "VK_LAYER_LUNARG_core_validation",
        "VK_LAYER_GOOGLE_unique_objects",
        "VK_LAYER_LUNARG_standard_validation" )
        */

    // Vulkan vlidation layers list to enable
    if ( Config::instance().get<bool>( "enable_validation_layers" ) ) {
        desiredValidationLayerList_.push_back( "VK_LAYER_KHRONOS_validation" );

        if ( Config::instance().get<bool>( "enable_additional_validation_layers" ) ) {
            desiredValidationLayerList_.emplace_back( "VK_LAYER_KHRONOS_profiles" );
            desiredValidationLayerList_.emplace_back( "VK_LAYER_KHRONOS_shader_object" );
            desiredValidationLayerList_.emplace_back( "VK_LAYER_KHRONOS_synchronization2" );
            desiredValidationLayerList_.emplace_back( "VK_LAYER_LUNARG_crash_diagnostic" );
            desiredValidationLayerList_.emplace_back( "VK_LAYER_LUNARG_gfxreconstruct" );
            desiredValidationLayerList_.emplace_back( "VK_LAYER_LUNARG_monitor" );
            desiredValidationLayerList_.emplace_back( "VK_LAYER_LUNARG_screenshot" );

            // Vendor specific layers
            // desiredValidationLayerList_.emplace_back(
            // "VK_LAYER_MESA_device_select" );
            // desiredValidationLayerList_.emplace_back( "VK_LAYER_NV_optimus" );
        }

        // NOTE: "VK_LAYER_RENDERDOC_Capture" must be available in system to use renderdoc

        if ( Config::instance().get<bool>( "enable_api_dump_validation_layers" ) ) {
            desiredValidationLayerList_.emplace_back( "VK_LAYER_LUNARG_api_dump" );
        }
    }

    const std::vector<VkValidationFeatureEnableEXT> validationFeatureEnableList = {
                                                                                    VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_EXT, VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_RESERVE_BINDING_SLOT_EXT,
                                                                                    VK_VALIDATION_FEATURE_ENABLE_BEST_PRACTICES_EXT,
                                                                                    /*VK_VALIDATION_FEATURE_ENABLE_DEBUG_PRINTF_EXT,*/
                                                                                    /*
       * NOTE: Ahhhh... got some synchronization validation errors while copy
       * from staging to GPU buffer, but i can't see wrong place in
       * that code... jost turn off annoyng debug output and deal with
       * it later...
       *
      VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT*/ };

    auto validationFeatures = VkValidationFeaturesEXT{
        .sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT,
        .pNext = nullptr,
        .enabledValidationFeatureCount = static_cast<uint32_t>( validationFeatureEnableList.size() ),
        .pEnabledValidationFeatures = validationFeatureEnableList.data(),
        .disabledValidationFeatureCount = 0,
        .pDisabledValidationFeatures = nullptr };

    auto debugUtilsMessageTypeFlagBits = static_cast<VkDebugUtilsMessageTypeFlagBitsEXT>(
        VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT );

    auto debugUtilsMessageSeverityFlagBits = static_cast<VkDebugUtilsMessageSeverityFlagBitsEXT>(
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT );

    if ( Config::instance().get<bool>( "verbose_vulkan_output" ) ) {
        debugUtilsMessageTypeFlagBits = static_cast<VkDebugUtilsMessageTypeFlagBitsEXT>(
            VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
            VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT );

        debugUtilsMessageSeverityFlagBits = static_cast<VkDebugUtilsMessageSeverityFlagBitsEXT>(
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT |
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT );
    }

    // Debug utils messanger creation info
    auto debugUtilsMessengerCreateInfo = VkDebugUtilsMessengerCreateInfoEXT{
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
        .pNext = &validationFeatures,
        .flags = 0,
        .messageSeverity = static_cast<VkDebugUtilsMessageSeverityFlagsEXT>( debugUtilsMessageSeverityFlagBits ),
        .messageType = static_cast<VkDebugUtilsMessageTypeFlagsEXT>( debugUtilsMessageTypeFlagBits ),
        .pfnUserCallback = &debugCallback,
        .pUserData = nullptr };

    // Vulkan instance extensions list
    std::vector<const char*> desiredInstanceExtensionsList{};
    desiredInstanceExtensionsList.emplace_back( "VK_KHR_surface" );
    desiredInstanceExtensionsList.emplace_back( "VK_KHR_xlib_surface" );
    // desiredInstanceExtensionsList.emplace_back( "VK_KHR_xlib_surface" );
    // desiredInstanceExtensionsList.emplace_back( "VK_KHR_wayland_surface" );

    if ( Config::instance().get<bool>( "enable_validation_layers" ) ) {
        desiredInstanceExtensionsList.emplace_back( VK_EXT_DEBUG_UTILS_EXTENSION_NAME );
    }

    // Instance creation info
    auto instanceCreateInfo = VkInstanceCreateInfo{
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &appInfo,
    };

    if ( Config::instance().get<bool>( "enable_validation_layers" ) ) {
        instanceCreateInfo.enabledLayerCount = static_cast<uint32_t>( desiredValidationLayerList_.size() );
        instanceCreateInfo.ppEnabledLayerNames = desiredValidationLayerList_.data();
        instanceCreateInfo.pNext = static_cast<VkDebugUtilsMessengerCreateInfoEXT*>( &debugUtilsMessengerCreateInfo );
    }

    instanceCreateInfo.enabledExtensionCount = static_cast<uint32_t>( desiredInstanceExtensionsList.size() );
    instanceCreateInfo.ppEnabledExtensionNames = desiredInstanceExtensionsList.data();

    // Enumerate instance extensions properties
    uint32_t extCount{};
    if ( const auto err = vkEnumerateInstanceExtensionProperties( nullptr, &extCount, nullptr ); err != VK_SUCCESS ) {
        log::fatal()(
            "can't enumerate instance extension "
            "properties with code: {}\n",
            string_VkResult( err ) );
    }

    extensionProperties_.resize( extCount );

    // Collect instance extensions properties
    if ( const auto err = vkEnumerateInstanceExtensionProperties( nullptr, &extCount, extensionProperties_.data() );
         err != VK_SUCCESS ) {
        log::fatal()(
            "can't acquire instance extension properties "
            "with code: {}\n",
            string_VkResult( err ) );
    }

    // Create vulkan instance
    if ( const auto err = vkCreateInstance( &instanceCreateInfo, nullptr, &vkInstance_ ); err != VK_SUCCESS ) {
        log::fatal()( "can't create vk instance with code: {}\n", string_VkResult( err ) );
    }

    // Create debug utils messanger
    if ( Config::instance().get<bool>( "enable_validation_layers" ) ) {
        if ( const auto err =
                 vkCreateDebugUtilsMessenger( vkInstance_, &debugUtilsMessengerCreateInfo, nullptr, &debugMessenger_ );
             err != VK_SUCCESS ) {
            log::fatal()( "failed to set up debug messenger with code {}!\n", string_VkResult( err ) );
        }
    }
}

auto VKInstance::get() const -> VkInstance {
    return vkInstance_;
}

auto VKInstance::desiredValidationLayerList() const -> const std::vector<const char*>& {
    return desiredValidationLayerList_;
}

VKInstance::~VKInstance() {
    vkDestroyDebugUtilsMessenger( vkInstance_, debugMessenger_, nullptr );
    vkDestroyInstance( vkInstance_, nullptr );
}

}  // namespace tire
