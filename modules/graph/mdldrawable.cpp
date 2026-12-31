module;

#include <cstddef>
#include <memory>
#include <utility>

#include <vulkan/vulkan.h>

export module graph : mdldrawable;

import models;

import : leaf;

namespace tire {

// ============================================================================
// ================================ MdlDrawable ===============================
// ============================================================================

// NOLINTNEXTLINE(cppcoreguidelines-virtual-class-destructor)
export struct MdlDrawable final : public Leaf {
public:
    MdlDrawable( std::shared_ptr<Mdl> mdl )
        : _mdl{ std::move( mdl ) } {}

    MdlDrawable( const MdlDrawable& other ) = delete;
    MdlDrawable( MdlDrawable&& other ) = delete;

    auto operator=( const MdlDrawable& other ) -> MdlDrawable& = delete;
    auto operator=( MdlDrawable&& other ) -> MdlDrawable& = delete;

    ~MdlDrawable() override = default;

    auto accept( Visitor& visitor ) -> void override {
        //
        visitor.apply( static_cast<Leaf&>( *this ) );
    }

    auto setLogicalFrame( size_t frame ) -> void {
        _logicalFrame = frame;
    }

    // Advances only the selected logical frame's pose group and records the draw commands.
    auto draw( const VkCommandBuffer cb, const float dt ) -> void {
        _animTime += dt;
        _mdl->recordLogicalFrameDrawCmd( cb, _logicalFrame, _animTime );
    }

    [[nodiscard]] auto descriptorSet() const -> VkDescriptorSet {
        //
        return _mdl->descriptorSet();
    }

private:
    std::shared_ptr<Mdl> _mdl{};

    float _animTime{};
    size_t _logicalFrame{};
};

}  // namespace tire
