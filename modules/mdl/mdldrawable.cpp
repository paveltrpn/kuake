module;

#include <array>
#include <cmath>
#include <cstddef>
#include <memory>

#include <vulkan/vulkan.h>
#include <vulkan/vk_enum_string_helper.h>

export module mdl : mdldrawable;

import graph;

import context;
import image;
import log;
import vkresources;

import : mdl;
import : buffer;

namespace tire {

// ============================================================================
// ================================ MdlDrawable ===============================
// ============================================================================

// Scene-graph leaf node wrapping a parsed MDL model. Builds an MdlBuffer at
// construction, expands skin 0 image 0 through the Quake palette into an own
// TextureImage and owns the sampler plus the combined image sampler
// descriptor set used by PipelineMdl. Animation is a fixed 10 poses/sec loop
// over the flattened pose list, advanced by the frame dt passed through the
// visitor. Accepts visitors as a plain Leaf so the graph module stays free
// of any mdl dependency; the paired MdlDrawVisitor downcasts to MdlDrawable
// to bind the descriptor set and record this draw command.
//
// NOLINTNEXTLINE(cppcoreguidelines-virtual-class-destructor)
export struct MdlDrawable final : public Leaf {
public:
    MdlDrawable( std::shared_ptr<Mdl> mdl, const std::array<std::byte, 768>& palette,
                 VkDescriptorSetLayout skinLayout )
        : _buffer{ std::make_unique<MdlBuffer>( mdl ) } {
        const auto header = mdl->header();
        const auto skins = mdl->skins();

        // Skin 0 image 0, expanded to RGBA by the Quake palette.
        auto skin = QImage{ header._skinWidth, header._skinHeight, std::move( skins[0]._images[0] ), palette };

        _texture = std::make_unique<TextureImage>( skin.width(), skin.height(), skin.data() );

        initSampler();
        initDescriptorSet( skinLayout );
    }

    MdlDrawable( const MdlDrawable& other ) = delete;
    MdlDrawable( MdlDrawable&& other ) = delete;

    auto operator=( const MdlDrawable& other ) -> MdlDrawable& = delete;
    auto operator=( MdlDrawable&& other ) -> MdlDrawable& = delete;

    ~MdlDrawable() override {
        vkDestroySampler( Context::instance().device(), _sampler, nullptr );
    }

    auto accept( Visitor& visitor ) -> void override {
        //
        visitor.apply( static_cast<Leaf&>( *this ) );
    }

    // Advances the animation accumulator (10 poses per second) and records
    // the vertex-bind + draw commands for the looping pose index.
    auto draw( const VkCommandBuffer cb, const float dt ) -> void {
        _animTime += dt;

        const auto poses = static_cast<float>( _buffer->framesCount() );
        const auto frame = static_cast<size_t>( std::fmod( _animTime * 10.0f, poses ) );

        _buffer->recordDrawCmd( cb, frame );
    }

    [[nodiscard]] auto descriptorSet() const -> VkDescriptorSet {
        //
        return _descSet;
    }

private:
    // Linear filtering with repeat addressing, mirrors UiVK font sampling.
    auto initSampler() -> void {
        const auto info = VkSamplerCreateInfo{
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

        if ( const auto err = vkCreateSampler( Context::instance().device(), &info, nullptr, &_sampler );
             err != VK_SUCCESS ) {
            log::fatal()( "MdlDrawable sampler creation failed: {}", string_VkResult( err ) );
        }
    }

    // Allocates one combined image sampler set from the shared descriptor
    // pool using the PipelineMdl set layout and writes own sampler + skin
    // image view into binding 0.
    auto initDescriptorSet( VkDescriptorSetLayout skinLayout ) -> void {
        const auto allocInfo = VkDescriptorSetAllocateInfo{
            //
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .pNext = nullptr,
            .descriptorPool = Context::instance().descriptorPool(),
            .descriptorSetCount = 1,
            .pSetLayouts = &skinLayout,
        };

        if ( const auto err = vkAllocateDescriptorSets( Context::instance().device(), &allocInfo, &_descSet );
             err != VK_SUCCESS ) {
            log::fatal()( "MdlDrawable descriptor set allocation failed: {}", string_VkResult( err ) );
        }

        const auto imageInfo = VkDescriptorImageInfo{
            //
            .sampler = _sampler,
            .imageView = _texture->view(),
            .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        };

        const auto write = VkWriteDescriptorSet{
            //
            .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
            .pNext = nullptr,
            .dstSet = _descSet,
            .dstBinding = 0,
            .descriptorCount = 1,
            .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            .pImageInfo = &imageInfo,
        };

        vkUpdateDescriptorSets( Context::instance().device(), 1, &write, 0, nullptr );
    }

private:
    std::unique_ptr<MdlBuffer> _buffer{};

    std::unique_ptr<TextureImage> _texture{};
    VkSampler _sampler{ VK_NULL_HANDLE };
    VkDescriptorSet _descSet{ VK_NULL_HANDLE };

    float _animTime{};
};

}  // namespace tire
