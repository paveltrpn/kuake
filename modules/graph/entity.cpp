module;

#include <cstddef>
#include <tuple>

export module graph : entity;

import algebra;

import : visitor;
import : group;
import : entitys;

namespace tire {

using namespace algebra;

constexpr auto d_worldScale = float{ 1.0f / 64.0f };

// ============================================================================
// =================== Drawable ===============================================
// ============================================================================

// NOLINTNEXTLINE(cppcoreguidelines-virtual-class-destructor)
export struct Entity : public Group {
public:
    Entity() = default;

    explicit Entity( const entity_t& entity )
        : _entity{ entity } {
        //
    }

    Entity( const Entity& other ) = delete;
    Entity( Entity&& other ) = delete;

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

    auto entity() const -> entity_t {
        //
        return _entity;
    }

    auto setEntity( const entity_t& entity ) -> void {
        //
        _entity = entity;
    }

    // When entity data updated this function need to be called.
    // Update a node matrix according to entity data.
    auto syncMatrixWithEntity() -> void {
        const auto [forward, right, up] = angleVectors( vector3f{ _entity.angles } );

        auto rotation = matrix4f{};
        for ( size_t i{}; i < vector3f::size; ++i ) {
            rotation[i] = forward[i];
            rotation[4 + i] = -right[i];
            rotation[8 + i] = up[i];
        }

        _matrix = translate( _entity.origin[0] * d_worldScale, _entity.origin[1] * d_worldScale,
                             _entity.origin[2] * d_worldScale ) *
                  rotation * scale( d_worldScale, d_worldScale, d_worldScale );
    }

private:
    matrix4f _matrix{};
    entity_t _entity{};
};

}  // namespace tire
