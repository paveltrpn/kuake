module;

#include <vector>

export module graph : lightvisitor;

import : visitor;
import : matrixstack;
import : light;
import : group;
import : stategroup;
import : transformgroup;

import algebra;

namespace tire {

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

}  // namespace tire
