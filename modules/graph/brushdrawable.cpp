module;

#include <cstddef>
#include <memory>
#include <span>
#include <utility>
#include <vector>
#include <format>

#include <vulkan/vulkan.h>
#include <vulkan/vk_enum_string_helper.h>

export module graph : brushdrawable;

import common;
import context;
import image;
import fileres;
import vkresources;
import models;

import : leaf;

namespace tire {

constexpr auto d_defaultBrushDrawableTexIndex = size_t{ 1 };

// ============================================================================
// ========================= BrushRenderResources =============================
// ============================================================================

export struct BrushRenderResources final {
public:
    BrushRenderResources( const Bsp* bsp, std::shared_ptr<Palette> palette, VkDescriptorSetLayout setLayout )
        : _palette{ std::move( palette ) } {
        auto atlas = bsp->lightmapAtlas();

        // Shared magenta fallback for missing or empty miptex slots, every
        // referenced slot of the bindless array must hold a valid descriptor.
        auto fallbackImage = Image{ 1, 1, Colori{ "#FF00FF" } };

        _fallbackTexture = std::make_unique<TextureImage>( fallbackImage );

        const auto& textures = bsp->textures();

        _baseTextures.reserve( textures.size() );

        for ( const auto& texture : textures ) {
            if ( ( texture._width > 0 ) && ( texture._height > 0 ) ) {
                _baseTextures.emplace_back( std::make_unique<BspTextureImage>( texture, _palette ) );
            } else {
                _baseTextures.emplace_back( nullptr );
            }
        }

        // Lightmap atlas built by Bsp at parse time, uploaded as its own
        // texture.
        auto atlasImage = Image{ static_cast<int32_t>( atlas._width ), static_cast<int32_t>( atlas._height ),
                                 std::move( atlas._pixels ) };

        _lightmapTexture = std::make_unique<TextureImage>( atlasImage );

        initSamplers();
        initDescriptorSet( setLayout );
    }

    BrushRenderResources( const BrushRenderResources& other ) = delete;
    BrushRenderResources( BrushRenderResources&& other ) = delete;

    auto operator=( const BrushRenderResources& other ) -> BrushRenderResources& = delete;
    auto operator=( BrushRenderResources&& other ) -> BrushRenderResources& = delete;

    ~BrushRenderResources() {
        auto device = Context::instance().device();

        vkDestroySampler( device, _lightmapSampler, nullptr );
        vkDestroySampler( device, _baseSampler, nullptr );
    }

    [[nodiscard]] auto descriptorSet() const -> VkDescriptorSet {
        //
        return _descSet;
    }

private:
    auto initSamplers() -> void {
        const auto baseInfo = VkSamplerCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .pNext = nullptr,
            .magFilter = VK_FILTER_LINEAR,
            .minFilter = VK_FILTER_LINEAR,
            .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
            .addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT,
            .addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT,
            .addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT,
            .mipLodBias = 0.0f,
            .minLod = 0.0f,
            .maxLod = VK_LOD_CLAMP_NONE,
        };

        {
            const auto err = vkCreateSampler( Context::instance().device(), &baseInfo, nullptr, &_baseSampler );
            exception::assert( ( err == VK_SUCCESS ), [&]{ return std::format( "failed to create base sampler with code {}!",
                                                                               string_VkResult( err ) ); } );
        }

        const auto lightmapInfo = VkSamplerCreateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .pNext = nullptr,
            .magFilter = VK_FILTER_LINEAR,
            .minFilter = VK_FILTER_LINEAR,
            .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
            .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .mipLodBias = 0.0f,
            .minLod = 0.0f,
            .maxLod = 0.0f,
        };

        {
            const auto err = vkCreateSampler( Context::instance().device(), &lightmapInfo, nullptr, &_lightmapSampler );
            exception::assert( ( err == VK_SUCCESS ), [&]{ return std::format( "failed to create lightmap sampler with code {}!",
                                                                               string_VkResult( err ) ); } );
        }
    }

    auto initDescriptorSet( VkDescriptorSetLayout setLayout ) -> void {
        const auto allocInfo = VkDescriptorSetAllocateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .pNext = nullptr,
            .descriptorPool = Context::instance().descriptorPool(),
            .descriptorSetCount = 1,
            .pSetLayouts = &setLayout,
        };

        {
            const auto err = vkAllocateDescriptorSets( Context::instance().device(), &allocInfo, &_descSet );
            exception::assert( ( err == VK_SUCCESS ), [&]{ return std::format( "failed to allocate descriptor set with code {}!",
                                                                               string_VkResult( err ) ); } );
        }

        const auto lightmapImageInfo = VkDescriptorImageInfo{
            //
            .sampler = _lightmapSampler,
            .imageView = _lightmapTexture->view(),
            .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        };

        // One image info per miptex slot, empty slots alias the fallback
        // view so every descriptor of the written range stays valid.
        auto baseImageInfos = std::vector<VkDescriptorImageInfo>{};
        baseImageInfos.reserve( _baseTextures.size() );

        for ( const auto& texture : _baseTextures ) {
            auto imageView = VkImageView{ VK_NULL_HANDLE };

            if ( texture != nullptr ) {
                imageView = texture->view();
            } else {
                imageView = _fallbackTexture->view();
            }

            baseImageInfos.emplace_back( VkDescriptorImageInfo{
                //
                .sampler = _baseSampler,
                .imageView = imageView,
                .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            } );
        }

        auto writes = std::vector<VkWriteDescriptorSet>{};

        // Zero-texture maps write nothing to binding 0, legal under
        // PARTIALLY_BOUND since no face references any slot.
        if ( !baseImageInfos.empty() ) {
            writes.push_back( VkWriteDescriptorSet{
                //
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .pNext = nullptr,
                .dstSet = _descSet,
                .dstBinding = 0,
                .dstArrayElement = 0,
                .descriptorCount = static_cast<uint32_t>( baseImageInfos.size() ),
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .pImageInfo = baseImageInfos.data(),
            } );
        }

        writes.push_back( VkWriteDescriptorSet{
            //
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .pNext = nullptr,
            .dstSet = _descSet,
            .dstBinding = 1,
            .dstArrayElement = 0,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .pImageInfo = &lightmapImageInfo,
        } );

        vkUpdateDescriptorSets( Context::instance().device(), static_cast<uint32_t>( writes.size() ), writes.data(), 0,
                                nullptr );
    }

private:
    std::shared_ptr<Palette> _palette{};

    // One texture per miptex slot, nullptr marks a missing or empty slot
    // whose descriptor aliases the fallback texture view.
    std::vector<std::unique_ptr<BspTextureImage>> _baseTextures{};

    std::unique_ptr<TextureImage> _fallbackTexture{};

    std::unique_ptr<TextureImage> _lightmapTexture{};

    VkSampler _baseSampler{ VK_NULL_HANDLE };
    VkSampler _lightmapSampler{ VK_NULL_HANDLE };

    VkDescriptorSet _descSet{ VK_NULL_HANDLE };
};

// ============================================================================
// ============================== BrushDrawable ===============================
// ============================================================================

// NOLINTNEXTLINE(cppcoreguidelines-virtual-class-destructor)
export struct BrushDrawable final : public Leaf {
public:
    BrushDrawable( std::shared_ptr<BrushRenderResources> resources, std::span<const BspFaceGeometry> geometry )
        : _resources{ std::move( resources ) }
        , _buffer{ std::make_unique<BspBuffer>( geometry ) } {}

    BrushDrawable( const BrushDrawable& other ) = delete;
    BrushDrawable( BrushDrawable&& other ) = delete;

    auto operator=( const BrushDrawable& other ) -> BrushDrawable& = delete;
    auto operator=( BrushDrawable&& other ) -> BrushDrawable& = delete;

    ~BrushDrawable() override = default;

    auto accept( Visitor& visitor ) -> void override {
        //
        visitor.apply( static_cast<Leaf&>( *this ) );
    }

    auto draw( const VkCommandBuffer cb ) -> void {
        //
        _buffer->recordDrawCmd( cb );
    }

    [[nodiscard]] auto descriptorSet() const -> VkDescriptorSet {
        //
        return _resources->descriptorSet();
    }

private:
    std::shared_ptr<BrushRenderResources> _resources{};
    std::unique_ptr<BspBuffer> _buffer{};
};

}  // namespace tire
