module;

#include <memory>

#include <vulkan/vulkan.h>

export module mdl : mdldrawable;

import graph;

import : mdl;
import : buffer;

namespace tire {

// ============================================================================
// ================================ MdlDrawable ===============================
// ============================================================================

// Scene-graph leaf node wrapping a parsed MDL model. Builds an MdlBuffer at
// construction and records the vertex-bind + draw commands for the given
// animation frame on demand. Accepts visitors as a plain Leaf so the
// graph module stays free of any mdl dependency; the paired MdlDrawVisitor
// downcasts to MdlDrawable to reach this draw command.
//
// NOLINTNEXTLINE(cppcoreguidelines-virtual-class-destructor)
export struct MdlDrawable final : public Leaf {
public:
    explicit MdlDrawable( std::shared_ptr<Mdl> mdl )
        : _buffer{ std::make_unique<MdlBuffer>( std::move( mdl ) ) } {
        //
    }

    MdlDrawable( const MdlDrawable& other ) = delete;
    MdlDrawable( MdlDrawable&& other ) = delete;

    auto operator=( const MdlDrawable& other ) -> MdlDrawable& = delete;
    auto operator=( MdlDrawable&& other ) -> MdlDrawable& = delete;

    ~MdlDrawable() override = default;

    auto accept( Visitor& visitor ) -> void override {
        //
        visitor.apply( static_cast<Leaf&>( *this ) );
    }

    auto draw( const VkCommandBuffer cb, const size_t frame ) -> void {
        //
        _buffer->recordDrawCmd( cb, frame );
    }

private:
    std::unique_ptr<MdlBuffer> _buffer{};
};

}  // namespace tire
