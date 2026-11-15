module;

export module graph : light;

import : leaf;
import : visitor;

import algebra;

namespace tire {

// ============================================================================
// ========================== OmniLightData ===================================
// ============================================================================

export struct OmniLightData {
    algebra::vector3f _position{};
    algebra::vector3f _color{};
    float _intensity{};
    float _radius{};
};

// ============================================================================
// ============================== Light =======================================
// ============================================================================

// Scene graph light leaf. Base for all concrete light node types - carries no
// data of its own, concrete lights (OmniLight) hold the parameters.
export struct Light : public Leaf {
    Light() = default;

    Light( const Light& other ) = delete;
    Light( Light&& other ) = delete;

    auto operator=( const Light& other ) -> Light& = delete;
    auto operator=( Light&& other ) -> Light& = delete;

    auto accept( Visitor& visitor ) -> void override {
        //
        visitor.apply( *this );
    }

protected:
    ~Light() override = default;
};

// ============================================================================
// ============================ OmniLight =====================================
// ============================================================================

// Omnidirectional point light with kogl defaults: white color, intensity 1.0,
// radius 10.0. Accepted as an OmniLight so light-collecting visitors dispatch
// through the typed Visitor::apply( OmniLight& ) overload without downcasts.
// NOLINTNEXTLINE(cppcoreguidelines-virtual-class-destructor)
export struct OmniLight : public Light {
public:
    OmniLight() = default;

    OmniLight( const OmniLight& other ) = delete;
    OmniLight( OmniLight&& other ) = delete;

    auto operator=( const OmniLight& other ) -> OmniLight& = delete;
    auto operator=( OmniLight&& other ) -> OmniLight& = delete;

    ~OmniLight() override = default;

    auto accept( Visitor& visitor ) -> void override {
        //
        visitor.apply( *this );
    }

    [[nodiscard]] auto color() const -> algebra::vector3f {
        //
        return _color;
    }

    auto setColor( const algebra::vector3f& color ) -> void {
        //
        _color = color;
    }

    [[nodiscard]] auto intensity() const -> float {
        //
        return _intensity;
    }

    auto setIntensity( const float intensity ) -> void {
        //
        _intensity = intensity;
    }

    [[nodiscard]] auto radius() const -> float {
        //
        return _radius;
    }

    auto setRadius( const float radius ) -> void {
        //
        _radius = radius;
    }

private:
    algebra::vector3f _color{ 1.0f, 1.0f, 1.0f };

    float _intensity{ 1.0f };

    float _radius{ 10.0f };
};

}  // namespace tire
