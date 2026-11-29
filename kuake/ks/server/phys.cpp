module;

#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>

export module server : phys;

import protocol;

namespace tire {

export struct PlayerStateSct {
    std::array<float, 3> _origin{};
    std::array<float, 3> _velocity{};
    std::array<float, 3> _viewAngles{};
};

// Tunables mirroring sv_ cvars.
export constexpr float _maxSpeed{ 320.0f };
export constexpr float _accelerate{ 10.0f };
export constexpr float _friction{ 6.0f };
export constexpr float _stopSpeed{ 100.0f };
export constexpr float _planeZ{ 0.0f };

export auto playerSpawn() -> PlayerStateSct {
    auto state = PlayerStateSct{};
    state._origin = { 0.0f, 0.0f, _planeZ };
    state._viewAngles = { 0.0f, 0.0f, 0.0f };
    return state;
}

// 1. Calculate planar wish velocity (mirrors SV_AirMove wishvel calculation).
export auto playerWishVelocity( const PlayerStateSct& state, const sproto::UserCmdSct& cmd ) -> std::array<float, 3> {
    const auto yawRad = cmd._viewAngles[1] * ( 3.14159265358979323846f / 180.0f );
    const auto forwardX = std::cos( yawRad );
    const auto forwardY = std::sin( yawRad );
    const auto rightX = std::sin( yawRad );
    const auto rightY = -std::cos( yawRad );

    const auto wishX = forwardX * cmd._forwardMove + rightX * cmd._sideMove;
    const auto wishY = forwardY * cmd._forwardMove + rightY * cmd._sideMove;

    return { wishX, wishY, 0.0f };
}

// 2. Friction (Exact match for SV_UserFriction).
export auto playerApplyFriction( PlayerStateSct& state, float dt ) -> void {
    const auto speed = std::hypot( state._velocity[0], state._velocity[1] );

    if ( speed <= 0.0f ) {
        return;
    }

    // Below the stop speed the control speed floors at _stopSpeed, so the
    // player stops in a fixed number of steps instead of asymptotically.
    auto control = speed;

    if ( speed < _stopSpeed ) {
        control = _stopSpeed;
    }

    auto newSpeed = speed - dt * control * _friction;

    if ( newSpeed < 0.0f ) {
        newSpeed = 0.0f;
    }

    const auto speedScale = newSpeed / speed;

    state._velocity[0] *= speedScale;
    state._velocity[1] *= speedScale;
}

// 3. Acceleration (Exact match for SV_Accelerate).
export auto playerAccelerate( PlayerStateSct& state, const std::array<float, 3>& wishDir, float wishSpeed, float dt )
    -> void {
    const auto currentSpeed = state._velocity[0] * wishDir[0] + state._velocity[1] * wishDir[1];
    const auto addSpeed = wishSpeed - currentSpeed;

    if ( addSpeed <= 0.0f ) {
        return;
    }

    const auto accelSpeed = std::fmin( _accelerate * wishSpeed * dt, addSpeed );

    state._velocity[0] += accelSpeed * wishDir[0];
    state._velocity[1] += accelSpeed * wishDir[1];
}

// 4. Collision stub (Future: SV_ClipMoveToEntity / SV_FlyMove).
export auto playerCollideAndSlide( PlayerStateSct& state, float dt ) -> void {
    (void)state;
    (void)dt;
}

// 5. Integration (Locks movement to X-Y plane for now).
export auto playerIntegrate( PlayerStateSct& state, float dt ) -> void {
    state._origin[0] += state._velocity[0] * dt;
    state._origin[1] += state._velocity[1] * dt;
    state._origin[2] = _planeZ;
    state._velocity[2] = 0.0f;
}

// Master pipeline: SV_ClientThink equivalent.
export auto playerApplyUserCmd( PlayerStateSct& state, const sproto::UserCmdSct& cmd, float dt ) -> void {
    const auto wish = playerWishVelocity( state, cmd );

    // Normalize wish direction and clamp wish speed.
    auto wishSpeed = std::hypot( wish[0], wish[1] );
    auto wishDir = std::array<float, 3>{ 0.0f, 0.0f, 0.0f };

    if ( wishSpeed > 0.0f ) {
        const auto invWishSpeed = 1.0f / wishSpeed;
        wishDir[0] = wish[0] * invWishSpeed;
        wishDir[1] = wish[1] * invWishSpeed;
    }

    if ( wishSpeed > _maxSpeed ) {
        wishSpeed = _maxSpeed;
    }

    // Execute physics pipeline in Quake's exact order.
    playerApplyFriction( state, dt );
    playerAccelerate( state, wishDir, wishSpeed, dt );
    playerCollideAndSlide( state, dt );
    playerIntegrate( state, dt );

    // Server is authoritative on angles (prevents client desync accumulation).
    state._viewAngles = cmd._viewAngles;
}

}  // namespace tire