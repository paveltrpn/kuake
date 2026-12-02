module;

#include <array>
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

constexpr auto d_rlevationBound{ 80.0f };

// Default pose constants: the camera starts exactly where the server
// counts from, so the first snapshot applies without a jump. The server
// spawns at origin (0, -5, 0) qu with viewangles (0, 0, 0) and the
// client camera transform maps that to scene units (quake scale 1/64,
// eye lifted by the 22 qu view height, azimuth 90 - yaw).
constexpr auto d_flyCameraDefaultEye = std::array<float, 3>{ 0.0f, -5.0f / 64.0f, 22.0f / 64.0f };
constexpr auto d_flyCameraDefaultAzimuth = float{ 90.0f };
constexpr auto d_flyCameraDefaultElevation = float{ 0.0f };
constexpr auto d_flyCameraDefaultFov = float{ 85.0f };
constexpr auto d_flyCameraDefaultAspect = float{ 16.0f / 9.0f };
constexpr auto d_flyCameraDefaultNcp = float{ 0.1f };
constexpr auto d_flyCameraDefaultFcp = float{ 100.0f };
constexpr auto d_flyCameraDefaultSpeed = float{ 2.0f };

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

        if ( _elevation > d_rlevationBound ) {
            _elevation = d_rlevationBound;
        }

        if ( _elevation < -d_rlevationBound ) {
            _elevation = -d_rlevationBound;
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
    float _fov{ d_flyCameraDefaultFov };
    float _aspect{ d_flyCameraDefaultAspect };
    float _ncp{ d_flyCameraDefaultNcp };
    float _fcp{ d_flyCameraDefaultFcp };
    float _speed{ d_flyCameraDefaultSpeed };

    algebra::vector3f _eye{ d_flyCameraDefaultEye };
    algebra::vector3f _look{ 0.0f, 1.0f, 0.0f };

    algebra::vector3f _zenith{ 0.0f, 0.0f, 1.0f };
    algebra::vector3f _right{ -1.0f, 0.0f, 0.0f };

    float _azimuth{ d_flyCameraDefaultAzimuth };
    float _elevation{ d_flyCameraDefaultElevation };
    float _roll{};

    unsigned _moveMask{};
};

}  // namespace tire
