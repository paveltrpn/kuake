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

    auto matrix() const -> matrix4f {
        //
        return _matrix;
    }

    auto setMatrix( const matrix4f& matrix ) -> void {
        //
        _matrix = matrix;
    }

    auto entity() const -> matrix4f {
        //
        return _matrix;
    }

    auto setEntity( const entity_t& entity ) -> void {
        //
        _entity = entity;
    }

    // When entity data updated this function need to be called.
    // Update a node matrix according to entity data.
    auto syncMatrixWithEntity() -> void {}

private:
    matrix4f _matrix{};
    entity_t _entity{};
};

}  // namespace tire
