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

    auto rotate( float azimuthOffset, float elevationOffset ) -> void;
    auto setMoveBit( FlyCameraMoveBits bit ) -> void;
    auto unsetMoveBit( FlyCameraMoveBits bit ) -> void;
    auto unsetMoveAll() -> void;
    auto traverse( float dt ) -> void;

    auto viewMatrix() -> algebra::matrix4f;
    [[nodiscard]] auto projectionMatrix() const -> algebra::matrix4f;

    [[nodiscard]] auto fov() const -> float;
    auto setFov( float value ) -> void;

    [[nodiscard]] auto aspect() const -> float;
    auto setAspect( float value ) -> void;

    [[nodiscard]] auto ncp() const -> float;
    auto setNcp( float value ) -> void;

    [[nodiscard]] auto fcp() const -> float;
    auto setFcp( float value ) -> void;

    [[nodiscard]] auto speed() const -> float;
    auto setSpeed( float value ) -> void;

    [[nodiscard]] auto eye() const -> algebra::vector3f;
    auto setEye( algebra::vector3f value ) -> void;

    [[nodiscard]] auto zenith() const -> algebra::vector3f;
    auto setZenith( algebra::vector3f value ) -> void;

    [[nodiscard]] auto azimuth() const -> float;
    auto setAzimuth( float value ) -> void;

    [[nodiscard]] auto elevation() const -> float;
    auto setElevation( float value ) -> void;

    [[nodiscard]] auto roll() const -> float;
    auto setRoll( float value ) -> void;

    [[nodiscard]] auto right() const -> algebra::vector3f;
    [[nodiscard]] auto look() const -> algebra::vector3f;

private:
    auto updateBasis() -> void;

    float _fov{ 45.0f };
    float _aspect{ 16.0f / 9.0f };
    float _ncp{ 0.1f };
    float _fcp{ 100.0f };
    float _speed{ 2.0f };

    algebra::vector3f _eye{ 0.0f, 0.0f, 4.0f };
    algebra::vector3f _zenith{ 0.0f, 1.0f, 0.0f };
    algebra::vector3f _right{ 1.0f, 0.0f, 0.0f };
    algebra::vector3f _look{ 0.0f, 0.0f, -1.0f };

    float _azimuth{};
    float _elevation{};
    float _roll{};

    unsigned _moveMask{};

    float _elevationBound{ 80.0f };
};

auto FlyCamera::rotate( float azimuthOffset, float elevationOffset ) -> void {
    _azimuth += azimuthOffset;

    if ( ( _azimuth > 360.0f ) || ( _azimuth < -360.0f ) ) {
        _azimuth = 0.0f;
    }

    _elevation += elevationOffset;

    if ( _elevation > _elevationBound ) {
        _elevation = _elevationBound;
    }

    if ( _elevation < -_elevationBound ) {
        _elevation = -_elevationBound;
    }
}

auto FlyCamera::setMoveBit( FlyCameraMoveBits bit ) -> void {
    //
    _moveMask |= 1u << static_cast<unsigned>( bit );
}

auto FlyCamera::unsetMoveBit( FlyCameraMoveBits bit ) -> void {
    //
    _moveMask &= ~( 1u << static_cast<unsigned>( bit ) );
}

auto FlyCamera::unsetMoveAll() -> void {
    //
    _moveMask = 0u;
}

auto FlyCamera::traverse( float dt ) -> void {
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

auto FlyCamera::viewMatrix() -> algebra::matrix4f {
    updateBasis();

    auto view = algebra::matrix4f{};
    view.lookAt( _eye, _eye + _look, _zenith );

    return view;
}

auto FlyCamera::projectionMatrix() const -> algebra::matrix4f {
    //
    return algebra::perspective<float>( _fov, _aspect, _ncp, _fcp );
}

auto FlyCamera::updateBasis() -> void {
    const auto azimuthRad = algebra::degToRad( _azimuth );
    const auto elevationRad = algebra::degToRad( _elevation );

    const auto sinAzimuth = std::sin( azimuthRad );
    const auto cosAzimuth = std::cos( azimuthRad );
    const auto sinElevation = std::sin( elevationRad );
    const auto cosElevation = std::cos( elevationRad );

    _look = algebra::vector3f{ cosElevation * sinAzimuth, sinElevation, -cosElevation * cosAzimuth };
    _right = algebra::vector3f{ cosAzimuth, 0.0f, sinAzimuth };
}

auto FlyCamera::fov() const -> float {
    //
    return _fov;
}

auto FlyCamera::setFov( float value ) -> void {
    //
    _fov = value;
}

auto FlyCamera::aspect() const -> float {
    //
    return _aspect;
}

auto FlyCamera::setAspect( float value ) -> void {
    //
    _aspect = value;
}

auto FlyCamera::ncp() const -> float {
    //
    return _ncp;
}

auto FlyCamera::setNcp( float value ) -> void {
    //
    _ncp = value;
}

auto FlyCamera::fcp() const -> float {
    //
    return _fcp;
}

auto FlyCamera::setFcp( float value ) -> void {
    //
    _fcp = value;
}

auto FlyCamera::speed() const -> float {
    //
    return _speed;
}

auto FlyCamera::setSpeed( float value ) -> void {
    //
    _speed = value;
}

auto FlyCamera::eye() const -> algebra::vector3f {
    //
    return _eye;
}

auto FlyCamera::setEye( algebra::vector3f value ) -> void {
    //
    _eye = value;
}

auto FlyCamera::zenith() const -> algebra::vector3f {
    //
    return _zenith;
}

auto FlyCamera::setZenith( algebra::vector3f value ) -> void {
    //
    _zenith = value;
}

auto FlyCamera::azimuth() const -> float {
    //
    return _azimuth;
}

auto FlyCamera::setAzimuth( float value ) -> void {
    //
    _azimuth = value;
}

auto FlyCamera::elevation() const -> float {
    //
    return _elevation;
}

auto FlyCamera::setElevation( float value ) -> void {
    //
    _elevation = value;
}

auto FlyCamera::roll() const -> float {
    //
    return _roll;
}

auto FlyCamera::setRoll( float value ) -> void {
    //
    _roll = value;
}

auto FlyCamera::right() const -> algebra::vector3f {
    //
    return _right;
}

auto FlyCamera::look() const -> algebra::vector3f {
    //
    return _look;
}

}  // namespace tire
