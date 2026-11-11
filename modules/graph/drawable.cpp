module;

#include <memory>

#include <vulkan/vulkan.h>

export module graph : drawable;

import mesh;

import : leaf;
import : visitor;

namespace tire {

// ============================================================================
// =================== Drawable ===============================================
// ============================================================================

// NOLINTNEXTLINE(cppcoreguidelines-virtual-class-destructor)
export struct Drawable : public Leaf {
public:
    explicit Drawable( const IndexedMesh& mesh )
        : _buffer{ std::make_unique<IndexedMeshBuffer>( mesh ) } {
        //
    }

    Drawable( const Drawable& other ) = delete;
    Drawable( Drawable&& other ) = delete;

    auto operator=( const Drawable& other ) -> Drawable& = delete;
    auto operator=( Drawable&& other ) -> Drawable& = delete;

    ~Drawable() override = default;

    auto accept( Visitor& visitor ) -> void override {
        //
        visitor.apply( *this );
    }

    auto draw( const VkCommandBuffer cb ) -> void {
        //
        _buffer->recordDrawCmd( cb );
    }

private:
    std::unique_ptr<MeshBuffer> _buffer{};
};

}  // namespace tire
