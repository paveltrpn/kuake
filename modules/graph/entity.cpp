module;

#include <memory>

#include <vulkan/vulkan.h>

export module graph : entity;

import mesh;
import algebra;

import : visitor;
import : node;
import : entitys;

namespace tire {

using namespace algebra;

// ============================================================================
// =================== Drawable ===============================================
// ============================================================================

// NOLINTNEXTLINE(cppcoreguidelines-virtual-class-destructor)
export struct Entity : public Node {
public:
    explicit Entity( const IndexedMesh& mesh ) {
        //
    }

    Entity( const Drawable& other ) = delete;
    Entity( Drawable&& other ) = delete;

    auto operator=( const Entity& other ) -> Entity& = delete;
    auto operator=( Entity&& other ) -> Entity& = delete;

    ~Entity() override = default;

    auto accept( Visitor& visitor ) -> void override {
        //
        visitor.apply( *this );
    }

private:
    matrix4f _matrix{};
};

}  // namespace tire
