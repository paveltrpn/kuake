module;

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <print>
#include <vector>

export module graph : lightvisitor;

import : visitor;
import : matrixstack;
import : light;
import : group;
import : stategroup;
import : transformgroup;

import algebra;
import pipeline;

namespace tire {

// Lights UBO byte layout (std140): vec4 posRadius[d_maxOmniLights] @ 0, vec4
// colorIntensity[d_maxOmniLights] @ 256, int lightsCount @ 512, padded to
// d_lightsUboBytes (block alignment 16). Shared by every draw visitor that
// uploads lights through the Pipeline lights virtuals.
constexpr auto d_lightsPosRadiusBytes = size_t{ d_maxOmniLights * sizeof( float ) * 4 };

constexpr auto d_lightsCountOffset = size_t{ d_lightsPosRadiusBytes * 2 };

// ============================================================================
// ===================== LightCollectorVisitor ================================
// ============================================================================

// Collects world-space omni light data for the current frame. Mirrors kogl's
// LightCollectorVisitor: descends through Groups and StateGroups, tracks the
// transform stack on TransformGroups and turns every OmniLight into an
// OmniLightData whose position is the stack top applied to the light node
// origin. Run per frame by Scene::walk before the DrawVisitor pass.
export struct LightCollectorVisitor final : public Visitor {
public:
    LightCollectorVisitor() = default;

    LightCollectorVisitor( const LightCollectorVisitor& other ) = delete;
    LightCollectorVisitor( LightCollectorVisitor&& other ) = delete;

    auto operator=( const LightCollectorVisitor& other ) -> LightCollectorVisitor& = delete;
    auto operator=( LightCollectorVisitor&& other ) -> LightCollectorVisitor& = delete;

    ~LightCollectorVisitor() override = default;

    auto apply( Group& node ) -> void override {
        //
        node.traverse( *this );
    }

    // Required - StateGroup::accept dispatches to the StateGroup overload,
    // without it the children of a StateGroup are never visited.
    auto apply( StateGroup& node ) -> void override {
        //
        node.traverse( *this );
    }

    auto apply( TransformGroup& node ) -> void override {
        _stack.push( node.matrix() );

        node.traverse( *this );

        _stack.pop();
    }

    auto apply( OmniLight& node ) -> void override {
        // Transform the light node origin (w = 1, no perspective divide) into
        // world space. matrix4f * vector3f operator* does not exist, so the
        // point transform goes through mult_vector4.
        const auto origin = algebra::vector4f{ algebra::vector3f{}, 1.0f };
        const auto world = _stack.top().mult_vector4( origin );

        const auto position = algebra::vector3f{ world.x(), world.y(), world.z() };

        _omniLights.push_back( OmniLightData{ position, node.color(), node.intensity(), node.radius() } );
    }

    [[nodiscard]] auto omniLights() const -> std::vector<OmniLightData> {
        //
        return _omniLights;
    }

private:
    MatrixStack _stack{};

    std::vector<OmniLightData> _omniLights{};
};

// Packs the collected omni lights into the lights UBO byte layout shared by
// every lights-consuming pipeline (per light: vec4 pos.xyz + radius, vec4
// color.xyz + intensity; int lightsCount after the 32 slots; unused slots
// zero-filled). Clamps to d_maxOmniLights with a warning on overflow.
export [[nodiscard]] auto packOmniLights( const std::vector<OmniLightData>& lights )
    -> std::array<std::byte, d_lightsUboBytes> {
    auto packed = std::array<std::byte, d_lightsUboBytes>{};

    auto count = lights.size();

    if ( count > d_maxOmniLights ) {
        std::println( "[warning] packOmniLights: {} omni lights collected, clamped to {}", count, d_maxOmniLights );

        count = d_maxOmniLights;
    }

    for ( size_t i{ 0 }; i < count; ++i ) {
        const auto& light = lights[i];

        const auto posRadius = std::array<float, 4>{ light._position.x(), light._position.y(), light._position.z(),
                                                     light._radius };

        const auto colorIntensity = std::array<float, 4>{ light._color.x(), light._color.y(), light._color.z(),
                                                          light._intensity };

        std::memcpy( packed.data() + i * sizeof( float ) * 4, posRadius.data(), sizeof( float ) * 4 );

        std::memcpy( packed.data() + d_lightsPosRadiusBytes + i * sizeof( float ) * 4, colorIntensity.data(),
                     sizeof( float ) * 4 );
    }

    const auto lightsCount = static_cast<int32_t>( count );

    std::memcpy( packed.data() + d_lightsCountOffset, &lightsCount, sizeof( int32_t ) );

    return packed;
}

}  // namespace tire
