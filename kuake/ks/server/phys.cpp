module;

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

export module server : phys;

import protocol;
import collide;
import log;

namespace tire {

namespace {

// Guards the one-shot stuck-player warning log.
bool stuckLogged{ false };

}  // namespace

// Player collision box: hull 1 size, standing (player hull parity).
constexpr auto d_playerMins = std::array<float, 3>{ -16.0f, -16.0f, -24.0f };
constexpr auto d_playerMaxs = std::array<float, 3>{ 16.0f, 16.0f, 32.0f };

// Tunables mirroring sv_ cvars.
constexpr float d_maxSpeed{ 320.0f };
constexpr float d_accelerate{ 10.0f };
constexpr float d_friction{ 6.0f };
constexpr float d_stopSpeed{ 100.0f };

// Quake movement constants (sv_phys.c / pmove.c parity).
constexpr float d_gravity{ 800.0f };        // sv_gravity
constexpr float d_jumpVelocity{ 270.0f };   // PlayerJump velocity_z add
constexpr float d_stepHeight{ 18.0f };      // STEPSIZE
constexpr float d_maxVelocity{ 2000.0f };   // sv_maxvelocity component clamp
constexpr float d_airWishCap{ 30.0f };      // SV_AirAccelerate wish speed cap
constexpr float d_stopEpsilon{ 0.1f };      // STOP_EPSILON velocity zero clamp
constexpr float d_walkableNormalZ{ 0.7f };  // Walkable plane threshold
constexpr float d_groundSnapSpeed{ 180.0f };  // Categorize skip threshold
constexpr size_t d_maxBumps{ 4 };             // Move loop bump count
constexpr size_t d_maxClipPlanes{ 5 };        // MAX_CLIP_PLANES

// ============================================================================
// ============== PlayerStateSct ==============================================
// ============================================================================

export struct PlayerStateSct {
    std::array<float, 3> _origin{};
    std::array<float, 3> _velocity{};
    std::array<float, 3> _viewAngles{};

    // FL_ONGROUND parity: true while standing on a walkable surface.
    bool _onground{ false };

    // FL_JUMPRELEASED parity: the jump key must be released before the next
    // jump, holding the key does not pogo.
    bool _jumpReleased{ true };
};

// Spawns the player at a map spawn spot: origin is feet level with the QC
// PutClientInServer +1 qu z nudge, yaw comes from the spot angle.
export auto playerSpawn( const SpawnPointSct& spot ) -> PlayerStateSct {
    auto state = PlayerStateSct{};
    state._origin = { spot._origin[0], spot._origin[1], spot._origin[2] + 1.0f };
    state._viewAngles = { 0.0f, spot._yaw, 0.0f };

    return state;
}

// Calculate planar wish velocity (mirrors SV_AirMove wishvel calculation).
export auto playerWishVelocity( const PlayerStateSct& state, const sproto::UserCmdSct& cmd ) -> std::array<float, 3> {
    (void)state;

    const auto yawRad = cmd._viewAngles[1] * ( std::numbers::pi_v<float> / 180.0f );
    const auto forwardX = std::cos( yawRad );
    const auto forwardY = std::sin( yawRad );
    const auto rightX = std::sin( yawRad );
    const auto rightY = -std::cos( yawRad );

    const auto wishX = forwardX * cmd._forwardMove + rightX * cmd._sideMove;
    const auto wishY = forwardY * cmd._forwardMove + rightY * cmd._sideMove;

    return { wishX, wishY, 0.0f };
}

// Friction (Exact match for SV_UserFriction), ground only.
export auto playerApplyFriction( PlayerStateSct& state, float dt ) -> void {
    const auto speed = std::hypot( state._velocity[0], state._velocity[1] );

    if ( speed <= 0.0f ) {
        return;
    }

    // Below the stop speed the control speed floors at _stopSpeed, so the
    // player stops in a fixed number of steps instead of asymptotically.
    auto control = speed;

    if ( speed < d_stopSpeed ) {
        control = d_stopSpeed;
    }

    auto newSpeed = speed - dt * control * d_friction;

    if ( newSpeed < 0.0f ) {
        newSpeed = 0.0f;
    }

    const auto speedScale = newSpeed / speed;

    state._velocity[0] *= speedScale;
    state._velocity[1] *= speedScale;
}

// Acceleration (Exact match for SV_Accelerate).
export auto playerAccelerate( PlayerStateSct& state, const std::array<float, 3>& wishDir, float wishSpeed, float dt )
    -> void {
    const auto currentSpeed = state._velocity[0] * wishDir[0] + state._velocity[1] * wishDir[1];
    const auto addSpeed = wishSpeed - currentSpeed;

    if ( addSpeed <= 0.0f ) {
        return;
    }

    const auto accelSpeed = std::fmin( d_accelerate * wishSpeed * dt, addSpeed );

    state._velocity[0] += accelSpeed * wishDir[0];
    state._velocity[1] += accelSpeed * wishDir[1];
}

// Air acceleration (SV_AirAccelerate / PM_AirAccelerate parity): the wish
// speed is capped at 30 for the velocity deficit, the acceleration term
// still uses the full wish speed so air control stays responsive.
export auto playerAirAccelerate( PlayerStateSct& state, const std::array<float, 3>& wishDir, float wishSpeed, float dt )
    -> void {
    auto wishSpd = wishSpeed;

    if ( wishSpd > d_airWishCap ) {
        wishSpd = d_airWishCap;
    }

    const auto currentSpeed = ( state._velocity[0] * wishDir[0] ) + ( state._velocity[1] * wishDir[1] ) +
                              ( state._velocity[2] * wishDir[2] );
    const auto addSpeed = wishSpd - currentSpeed;

    if ( addSpeed <= 0.0f ) {
        return;
    }

    auto accelSpeed = d_accelerate * wishSpeed * dt;

    if ( accelSpeed > addSpeed ) {
        accelSpeed = addSpeed;
    }

    state._velocity[0] += accelSpeed * wishDir[0];
    state._velocity[1] += accelSpeed * wishDir[1];
    state._velocity[2] += accelSpeed * wishDir[2];
}

// Velocity bound (SV_CheckVelocity parity): clamps every component to the
// sv_maxvelocity magnitude.
export auto playerCheckVelocity( PlayerStateSct& state ) -> void {
    for ( size_t i = 0; i < 3; ++i ) {
        if ( state._velocity[i] > d_maxVelocity ) {
            state._velocity[i] = d_maxVelocity;
        }

        if ( state._velocity[i] < -d_maxVelocity ) {
            state._velocity[i] = -d_maxVelocity;
        }
    }
}

// Slides a velocity off a plane (SV_ClipVelocity parity): the given
// overbounce backoff, components inside the stop epsilon are zeroed.
auto clipVelocity( const std::array<float, 3>& in, const std::array<float, 3>& normal, float overbounce )
    -> std::array<float, 3> {
    const auto backoff = ( in[0] * normal[0] ) + ( in[1] * normal[1] ) + ( in[2] * normal[2] );
    const auto scaled = backoff * overbounce;

    auto out = std::array<float, 3>{};

    for ( size_t i = 0; i < 3; ++i ) {
        auto value = in[i] - ( normal[i] * scaled );

        if ( ( value < d_stopEpsilon ) && ( value > -d_stopEpsilon ) ) {
            value = 0.0f;
        }

        out[i] = value;
    }

    return out;
}

// ============================================================================
// ============== FlyMoveSct ==================================================
// ============================================================================

// Working result of one full slide attempt: moved origin, clipped velocity
// and whether a plane blocked the move.
export struct FlyMoveSct {
    std::array<float, 3> _origin{};
    std::array<float, 3> _velocity{};
    bool _blocked{ false };
};

// Full-hull sweep slide (SV_FlyMove / PM_StepSlideMove_ parity): up to
// d_maxBumps sweeps per move, each trace covers the remaining time so
// there is no tunneling. A start inside solid freezes the move with zero
// velocity (Quake stuck behavior), hits advance the origin and clip the
// velocity against the accumulated planes with a two-plane crease fallback.
export auto flyMove( const HullSct& hull, std::array<float, 3> origin, const std::array<float, 3>& velocity, float dt )
    -> FlyMoveSct {
    auto result = FlyMoveSct{};
    result._origin = origin;
    result._velocity = velocity;

    const auto primalVelocity = velocity;

    auto originalVelocity = velocity;

    auto planes = std::array<std::array<float, 3>, d_maxClipPlanes>{};
    auto numPlanes = size_t{ 0 };

    auto timeLeft = dt;

    for ( size_t bump = 0; bump < d_maxBumps; ++bump ) {
        if ( ( result._velocity[0] == 0.0f ) && ( result._velocity[1] == 0.0f ) && ( result._velocity[2] == 0.0f ) ) {
            break;
        }

        auto end = std::array<float, 3>{};

        for ( size_t i = 0; i < 3; ++i ) {
            end[i] = result._origin[i] + ( timeLeft * result._velocity[i] );
        }

        const auto trace = traceBox( hull, result._origin, d_playerMins, d_playerMaxs, end );

        if ( trace._allSolid ) {
            // Trapped inside solid world: freeze in place (Quake parity).
            if ( !stuckLogged ) {
                stuckLogged = true;

                log::warning( "phys: player trace started solid, movement frozen" );
            }

            result._velocity = { 0.0f, 0.0f, 0.0f };

            return result;
        }

        if ( trace._fraction > 0.0f ) {
            // Actually covered some distance.
            result._origin = trace._endPos;
            originalVelocity = result._velocity;
            numPlanes = 0;
        }

        if ( trace._fraction == 1.0f ) {
            break;  // Moved the entire distance.
        }

        // Clipped against a plane, remember it and spend the time.
        result._blocked = true;

        timeLeft -= timeLeft * trace._fraction;

        if ( numPlanes >= d_maxClipPlanes ) {
            result._velocity = { 0.0f, 0.0f, 0.0f };

            break;
        }

        planes[numPlanes] = trace._plane._normal;
        ++numPlanes;

        // Modify the original velocity so it parallels all accumulated
        // planes, the first clip that survives every other plane wins.
        auto clipped = std::array<float, 3>{};
        auto found = false;

        for ( size_t i = 0; i < numPlanes; ++i ) {
            clipped = clipVelocity( originalVelocity, planes[i], 1.0f );

            auto ok = true;

            for ( size_t j = 0; j < numPlanes; ++j ) {
                if ( j == i ) {
                    continue;
                }

                const auto facing = ( clipped[0] * planes[j][0] ) + ( clipped[1] * planes[j][1] ) +
                                    ( clipped[2] * planes[j][2] );

                if ( facing < 0.0f ) {
                    ok = false;

                    break;
                }
            }

            if ( ok ) {
                found = true;

                break;
            }
        }

        if ( found ) {
            result._velocity = clipped;

            continue;
        }

        // Every per-plane clip conflicted: follow the two-plane crease
        // (Quake corner parity), a single plane always clips.
        if ( numPlanes == 1 ) {
            result._velocity = clipVelocity( originalVelocity, planes[0], 1.0f );
        } else {
            const auto a = planes[0];
            const auto b = planes[1];

            const auto dir = std::array<float, 3>{ ( a[1] * b[2] ) - ( a[2] * b[1] ),
                                                   ( a[2] * b[0] ) - ( a[0] * b[2] ),
                                                   ( a[0] * b[1] ) - ( a[1] * b[0] ) };

            const auto along = ( dir[0] * primalVelocity[0] ) + ( dir[1] * primalVelocity[1] ) +
                               ( dir[2] * primalVelocity[2] );

            result._velocity = { dir[0] * along, dir[1] * along, dir[2] * along };
        }
    }

    return result;
}

// Ground move with step-up (PM_StepSlideMove parity): slides along walls,
// then when blocked while walking retries the move from a raised position
// and accepts the result when it lands on a walkable floor and makes more
// horizontal progress than the plain slide.
export auto stepSlideMove( PlayerStateSct& state, const HullSct& hull, bool allowStep, float dt ) -> void {
    const auto startOrigin = state._origin;
    const auto primalVelocity = state._velocity;
    const auto wasOnGround = state._onground;

    const auto slide = flyMove( hull, state._origin, state._velocity, dt );

    state._origin = slide._origin;
    state._velocity = slide._velocity;

    // Step attempt: only while walking on the ground, blocked by a wall,
    // and not moving upward.
    if ( !allowStep || !wasOnGround || !slide._blocked || ( primalVelocity[2] > 0.0f ) ) {
        return;
    }

    // Probe the headroom above the start position first.
    const auto upEnd = std::array<float, 3>{ startOrigin[0], startOrigin[1], startOrigin[2] + d_stepHeight };

    const auto upTrace = traceBox( hull, startOrigin, d_playerMins, d_playerMaxs, upEnd );

    if ( upTrace._allSolid || upTrace._startSolid || ( upTrace._fraction < 1.0f ) ) {
        return;  // Cannot step up.
    }

    // Redo the slide from the raised position with the original velocity.
    const auto raisedOrigin =
        std::array<float, 3>{ startOrigin[0], startOrigin[1], startOrigin[2] + d_stepHeight };

    auto stepped = flyMove( hull, raisedOrigin, primalVelocity, dt );

    // Trace down the step height, only a walkable landing counts.
    const auto downEnd =
        std::array<float, 3>{ stepped._origin[0], stepped._origin[1], stepped._origin[2] - d_stepHeight };

    const auto downTrace = traceBox( hull, stepped._origin, d_playerMins, d_playerMaxs, downEnd );

    if ( ( downTrace._fraction == 1.0f ) || ( downTrace._plane._normal[2] < d_walkableNormalZ ) ) {
        return;  // Did not land on a walkable step floor.
    }

    stepped._origin = downTrace._endPos;

    // Accept the step only when it made more horizontal progress than the
    // plain slide, otherwise keep the slide result.
    const auto slideDx = state._origin[0] - startOrigin[0];
    const auto slideDy = state._origin[1] - startOrigin[1];
    const auto slideProgress = ( slideDx * slideDx ) + ( slideDy * slideDy );

    const auto stepDx = stepped._origin[0] - startOrigin[0];
    const auto stepDy = stepped._origin[1] - startOrigin[1];
    const auto stepProgress = ( stepDx * stepDx ) + ( stepDy * stepDy );

    if ( stepProgress <= slideProgress ) {
        return;
    }

    state._origin = stepped._origin;
    state._velocity = stepped._velocity;
    state._onground = true;
}

// Ground categorization (PM_CategorizePosition parity): skipped while the
// player moves upward fast, a walkable hit within 2 qu snaps the origin z
// and sets the ground flag.
export auto playerCategorizePosition( PlayerStateSct& state, const HullSct& hull ) -> void {
    if ( state._velocity[2] > d_groundSnapSpeed ) {
        state._onground = false;

        return;
    }

    const auto downEnd = std::array<float, 3>{ state._origin[0], state._origin[1], state._origin[2] - 2.0f };

    const auto trace = traceBox( hull, state._origin, d_playerMins, d_playerMaxs, downEnd );

    if ( ( trace._fraction == 1.0f ) || ( trace._plane._normal[2] < d_walkableNormalZ ) ) {
        state._onground = false;

        return;
    }

    state._onground = true;
    state._origin[2] = trace._endPos[2];
}

// Master pipeline: SV_ClientThink + QW pmove order.
export auto playerApplyUserCmd( PlayerStateSct& state, const sproto::UserCmdSct& cmd, float dt, const HullSct& hull )
    -> void {
    // Server is authoritative on angles (prevents client desync accumulation).
    state._viewAngles = cmd._viewAngles;

    // Jump handling (PlayerJump / PM_CheckJump parity): held-level intent
    // with a jump-released edge guard so holding the key does not pogo.
    if ( ( cmd._buttons & sproto::d_buttonJump ) != 0 ) {
        if ( state._onground && state._jumpReleased ) {
            state._velocity[2] += d_jumpVelocity;
            state._jumpReleased = false;
            state._onground = false;
        }
    } else {
        state._jumpReleased = true;
    }

    // Gravity applies while airborne.
    if ( !state._onground ) {
        state._velocity[2] -= d_gravity * dt;
    }

    playerCheckVelocity( state );

    // Calculate planar wish velocity (mirrors SV_AirMove wishvel calculation).
    const auto wish = playerWishVelocity( state, cmd );

    // Normalize wish direction and clamp wish speed.
    auto wishSpeed = std::hypot( wish[0], wish[1] );
    auto wishDir = std::array<float, 3>{ 0.0f, 0.0f, 0.0f };

    if ( wishSpeed > 0.0f ) {
        const auto invWishSpeed = 1.0f / wishSpeed;
        wishDir[0] = wish[0] * invWishSpeed;
        wishDir[1] = wish[1] * invWishSpeed;
    }

    if ( wishSpeed > d_maxSpeed ) {
        wishSpeed = d_maxSpeed;
    }

    if ( state._onground ) {
        // Ground path: friction, acceleration, planar move with step-up.
        playerApplyFriction( state, dt );
        playerAccelerate( state, wishDir, wishSpeed, dt );

        state._velocity[2] = 0.0f;

        stepSlideMove( state, hull, true, dt );
    } else {
        // Air path: accelerate with the wish speed capped at 30
        // (SV_AirAccelerate parity), plain slide without stepping.
        playerAirAccelerate( state, wishDir, wishSpeed, dt );

        stepSlideMove( state, hull, false, dt );
    }

    playerCategorizePosition( state, hull );
}

}  // namespace tire
