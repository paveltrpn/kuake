module;

#include <cmath>

export module graph : flycamera;

import algebra;

namespace tire {

export enum class FlyCameraMoveBits {
    //
    NONE,
    FORWARD,
    BACKWARD,
    LEFT,
    RIGHT,
    UP,
    DOWN
};

// ============================================================================
// =================== FlyCamera ==============================================
// ============================================================================

export struct FlyCamera final {
public:
    FlyCamera() = default;

    FlyCamera( const FlyCamera& other ) = delete;
    FlyCamera( FlyCamera&& other ) = delete;

    auto operator=( const FlyCamera& other ) -> FlyCamera& = delete;
    auto operator=( FlyCamera&& other ) -> FlyCamera& = delete;

    ~FlyCamera() = default;

    auto rotate( float azimuthOffset, float elevationOffset ) -> void {
        _azimuth += azimuthOffset;

        if ( ( _azimuth > 360.0f ) || ( _azimuth < -360.0f ) ) {
            _azimuth = 0.0f;
        }

        _elevation += elevationOffset;

        if ( _elevation > kElevationBound ) {
            _elevation = kElevationBound;
        }

        if ( _elevation < -kElevationBound ) {
            _elevation = -kElevationBound;
        }
    }

    auto setMoveBit( FlyCameraMoveBits bit ) -> void {
        //
        _moveMask |= 1u << static_cast<unsigned>( bit );
    }

    auto unsetMoveBit( FlyCameraMoveBits bit ) -> void {
        //
        _moveMask &= ~( 1u << static_cast<unsigned>( bit ) );
    }

    auto unsetMoveAll() -> void {
        //
        _moveMask = 0u;
    }

    auto traverse( float dt ) -> void {
        updateBasis();

        auto velocity = algebra::vector3f{};

        if ( ( _moveMask & ( 1u << static_cast<unsigned>( FlyCameraMoveBits::FORWARD ) ) ) != 0u ) {
            velocity += _look;
        }

        if ( ( _moveMask & ( 1u << static_cast<unsigned>( FlyCameraMoveBits::BACKWARD ) ) ) != 0u ) {
            velocity -= _look;
        }

        if ( ( _moveMask & ( 1u << static_cast<unsigned>( FlyCameraMoveBits::RIGHT ) ) ) != 0u ) {
            velocity += _right;
        }

        if ( ( _moveMask & ( 1u << static_cast<unsigned>( FlyCameraMoveBits::LEFT ) ) ) != 0u ) {
            velocity -= _right;
        }

        velocity.normalizeSelf();

        _eye += velocity.scale( _speed * dt );
    }

    auto viewMatrix() -> algebra::matrix4f {
        updateBasis();

        auto view = algebra::matrix4f{};
        view.lookAt( _eye, _eye + _look, _zenith );

        return view;
    }

    [[nodiscard]]
    auto projectionMatrix() const -> algebra::matrix4f {
        //
        return algebra::perspective<float>( _fov, _aspect, _ncp, _fcp );
    }

    [[nodiscard]]
    auto fov() const -> float {
        //
        return _fov;
    }

    auto setFov( float value ) -> void {
        //
        _fov = value;
    }

    [[nodiscard]]
    auto aspect() const -> float {
        //
        return _aspect;
    }

    auto setAspect( float value ) -> void {
        //
        _aspect = value;
    }

    [[nodiscard]]
    auto ncp() const -> float {
        //
        return _ncp;
    }

    auto setNcp( float value ) -> void {
        //
        _ncp = value;
    }

    [[nodiscard]]
    auto fcp() const -> float {
        //
        return _fcp;
    }

    auto setFcp( float value ) -> void {
        //
        _fcp = value;
    }

    [[nodiscard]]
    auto speed() const -> float {
        //
        return _speed;
    }

    auto setSpeed( float value ) -> void {
        //
        _speed = value;
    }

    [[nodiscard]]
    auto eye() const -> algebra::vector3f {
        //
        return _eye;
    }

    auto setEye( algebra::vector3f value ) -> void {
        //
        _eye = value;
    }

    [[nodiscard]]
    auto zenith() const -> algebra::vector3f {
        //
        return _zenith;
    }

    auto setZenith( algebra::vector3f value ) -> void {
        //
        _zenith = value;
    }

    [[nodiscard]]
    auto azimuth() const -> float {
        //
        return _azimuth;
    }

    auto setAzimuth( float value ) -> void {
        //
        _azimuth = value;
    }

    [[nodiscard]]
    auto elevation() const -> float {
        //
        return _elevation;
    }

    auto setElevation( float value ) -> void {
        //
        _elevation = value;
    }

    [[nodiscard]]
    auto roll() const -> float {
        //
        return _roll;
    }

    auto setRoll( float value ) -> void {
        //
        _roll = value;
    }

    [[nodiscard]]
    auto right() const -> algebra::vector3f {
        //
        return _right;
    }

    [[nodiscard]]
    auto look() const -> algebra::vector3f {
        //
        return _look;
    }

private:
    auto updateBasis() -> void {
        const auto azimuthRad = algebra::degToRad( _azimuth );
        const auto elevationRad = algebra::degToRad( _elevation );

        const auto sinAzimuth = std::sin( azimuthRad );
        const auto cosAzimuth = std::cos( azimuthRad );
        const auto sinElevation = std::sin( elevationRad );
        const auto cosElevation = std::cos( elevationRad );

        // right-handed: +x right, +y ahead, +z up
        _look = algebra::vector3f{ cosElevation * sinAzimuth, cosElevation * cosAzimuth, sinElevation };
        _right = algebra::vector3f{ cosAzimuth, -sinAzimuth, 0.0f };
    }

private:
    float _fov{ 45.0f };
    float _aspect{ 16.0f / 9.0f };
    float _ncp{ 0.1f };
    float _fcp{ 100.0f };
    float _speed{ 2.0f };

    algebra::vector3f _eye{ 0.0f, -5.0f, 0.0f };
    algebra::vector3f _look{ 0.0f, 1.0f, 0.0f };

    algebra::vector3f _zenith{ 0.0f, 0.0f, 1.0f };
    algebra::vector3f _right{ -1.0f, 0.0f, 0.0f };

    float _azimuth{};
    float _elevation{};
    float _roll{};

    unsigned _moveMask{};

private:
    static constexpr float kElevationBound{ 80.0f };
};

}  // namespace tire
