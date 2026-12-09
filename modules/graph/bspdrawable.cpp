module;

#include <array>
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

#include <vulkan/vulkan.h>
#include <vulkan/vk_enum_string_helper.h>

export module graph : bspdrawable;

import context;
import image;
import log;
import vkresources;
import bsp;

import : leaf;

namespace tire {

constexpr auto d_defaultBspDrawableTexIndex = size_t{ 1 };

// ============================================================================
// ============================== BspDrawable =================================
// ============================================================================

// NOLINTNEXTLINE(cppcoreguidelines-virtual-class-destructor)
export struct BspDrawable final : public Leaf {
public:
    BspDrawable( const Bsp* bsp, const std::array<std::byte, 768>& palette, VkDescriptorSetLayout setLayout ) {
        auto atlas = bsp->lightmapAtlas();

        // TODO: pick the first miptex with pixel data.
        const auto& textures = bsp->textures();
        const auto& texture = textures[d_defaultBspDrawableTexIndex];

        _baseTexture = std::make_unique<BspTextureImage>( texture, palette );

        // Lightmap atlas built by Bsp at parse time, uploaded as its own
        // texture.
        auto atlasImage = Image{ static_cast<int32_t>( atlas._width ), static_cast<int32_t>( atlas._height ),
                                 std::move( atlas._pixels ) };

        _lightmapTexture = std::make_unique<TextureImage>( atlasImage );

        _buffer = std::make_unique<BspBuffer>( bsp->faceGeometry() );

        initSamplers();
        initDescriptorSet( setLayout );
    }

    BspDrawable( const BspDrawable& other ) = delete;
    BspDrawable( BspDrawable&& other ) = delete;

    auto operator=( const BspDrawable& other ) -> BspDrawable& = delete;
    auto operator=( BspDrawable&& other ) -> BspDrawable& = delete;

    ~BspDrawable() override {
        auto device = Context::instance().device();

        vkDestroySampler( device, _lightmapSampler, nullptr );
        vkDestroySampler( device, _baseSampler, nullptr );
    }

    auto accept( Visitor& visitor ) -> void override {
        //
        visitor.apply( static_cast<Leaf&>( *this ) );
    }

    // Records the vertex-bind + draw commands for the whole expanded map
    // geometry.
    auto draw( const VkCommandBuffer cb ) -> void {
        //
        _buffer->recordDrawCmd( cb );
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

        if ( const auto err = vkCreateSampler( Context::instance().device(), &baseInfo, nullptr, &_baseSampler );
             err != VK_SUCCESS ) {
            log::fatal( "BspDrawable base sampler creation failed: {}", string_VkResult( err ) );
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

        if ( const auto err =
                 vkCreateSampler( Context::instance().device(), &lightmapInfo, nullptr, &_lightmapSampler );
             err != VK_SUCCESS ) {
            log::fatal( "BspDrawable lightmap sampler creation failed: {}", string_VkResult( err ) );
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

        if ( const auto err = vkAllocateDescriptorSets( Context::instance().device(), &allocInfo, &_descSet );
             err != VK_SUCCESS ) {
            log::fatal( "BspDrawable descriptor set allocation failed: {}", string_VkResult( err ) );
        }

        const auto baseImageInfo = VkDescriptorImageInfo{
            //
            .sampler = _baseSampler,
            .imageView = _baseTexture->view(),
            .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        };

        const auto lightmapImageInfo = VkDescriptorImageInfo{
            //
            .sampler = _lightmapSampler,
            .imageView = _lightmapTexture->view(),
            .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        };

        const auto writes = std::array<VkWriteDescriptorSet, 2>{
            VkWriteDescriptorSet{
                //
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .pNext = nullptr,
                .dstSet = _descSet,
                .dstBinding = 0,
                .dstArrayElement = 0,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .pImageInfo = &baseImageInfo,
            },
            VkWriteDescriptorSet{
                //
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .pNext = nullptr,
                .dstSet = _descSet,
                .dstBinding = 1,
                .dstArrayElement = 0,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .pImageInfo = &lightmapImageInfo,
            },
        };

        vkUpdateDescriptorSets( Context::instance().device(), static_cast<uint32_t>( writes.size() ), writes.data(), 0,
                                nullptr );
    }

private:
    std::unique_ptr<BspBuffer> _buffer{};

    std::unique_ptr<BspTextureImage> _baseTexture{};
    std::unique_ptr<TextureImage> _lightmapTexture{};

    VkSampler _baseSampler{ VK_NULL_HANDLE };
    VkSampler _lightmapSampler{ VK_NULL_HANDLE };

    VkDescriptorSet _descSet{ VK_NULL_HANDLE };
};

}  // namespace tire
