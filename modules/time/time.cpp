module;

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <limits>
#include <mutex>
#include <print>
#include <stdexcept>
#include <thread>

export module time : time;

namespace tire {

// ============================================================================
// =================== Time ===================================================
// ============================================================================

export struct Time final {
    Time( const Time& rhs ) = delete;
    Time( Time&& rhs ) = delete;
    auto operator=( const Time& rhs ) -> Time& = delete;
    auto operator=( Time&& rhs ) -> Time& = delete;

    static auto init() -> void {
        if ( _initSuccess ) {
            // NOTE: warning
            std::println( "Warning: Singleton already initialized. Ignoring new arguments." );
        }

        std::call_once( _initFlag, [&]() -> void {
            _instance.store( new Time{} );
            _initSuccess = true;
        } );
    }

    auto shutdown() -> void {
        //
        // No-op
    }

    [[nodiscard]]
    static auto ptr() -> Time* {
        const auto ptr = _instance.load();

        if ( !ptr ) {
            throw std::runtime_error( "Time singleton must be initialized via init() before retrieving a instance." );
        }

        return ptr;
    }

    [[nodiscard]]
    static auto instance() -> Time& {
        return *Time::ptr();
    }

    // Monotonic seconds with an arbitrary epoch, only differences are
    // meaningful (ironwail Sys_DoubleTime parity).
    [[nodiscard]]
    static auto sysDoubleTime() -> double {
        const auto now = std::chrono::steady_clock::now();

        return std::chrono::duration<double>( now.time_since_epoch() ).count();
    }

    // Plain millisecond sleep (ironwail Sys_Sleep parity).
    static auto sysSleep( double msec ) -> void {
        std::this_thread::sleep_for( std::chrono::milliseconds( static_cast<long long>( msec ) ) );
    }

    // Advances realtime and recomputes the frame duration, also feeds the
    // frame statistics accumulators (ironwail Host_AdvanceTime parity, the
    // timescale/framerate adjustments are out of scope until such cvars
    // exist).
    static auto hostAdvanceTime( double dt ) -> void {
        auto* ptr = Time::ptr();

        ptr->_realTime += dt;

        ptr->_rawFrameTime = ptr->_realTime - ptr->_oldRealTime;
        ptr->_frameTime = ptr->_rawFrameTime;
        ptr->_oldRealTime = ptr->_realTime;

        if ( ptr->_frameTime < ptr->_minFrameDuration ) {
            ptr->_minFrameDuration = ptr->_frameTime;
        }

        if ( ptr->_frameTime > ptr->_maxFrameDuration ) {
            ptr->_maxFrameDuration = ptr->_frameTime;
        }

        ++ptr->_frameCountAccumulator;
        ptr->_frameDurationAccumulator += ptr->_frameTime;
    }

    // Frame duration the render work should be based on.
    [[nodiscard]]
    static auto frameTime() -> float {
        const auto* ptr = Time::ptr();

        return static_cast<float>( ptr->_frameTime );
    }

    // Unscaled frame duration, host_frametime before adjustments.
    [[nodiscard]]
    static auto rawFrameTime() -> float {
        const auto* ptr = Time::ptr();

        return static_cast<float>( ptr->_rawFrameTime );
    }

    [[nodiscard]]
    static auto realTime() -> double {
        const auto* ptr = Time::ptr();

        return ptr->_realTime;
    }

    // Mean frame duration in seconds over the accumulated frame span,
    // guarded to zero while no frames were counted.
    [[nodiscard]]
    static auto averageFrameDuration() -> double {
        const auto* ptr = Time::ptr();

        if ( ptr->_frameCountAccumulator == 0 ) {
            return 0.0;
        }

        return ptr->_frameDurationAccumulator / static_cast<double>( ptr->_frameCountAccumulator );
    }

    [[nodiscard]]
    static auto framesPerSecond() -> float {
        const auto* ptr = Time::ptr();

        if ( ptr->_frameDurationAccumulator <= 0.0 ) {
            return 0.0f;
        }

        return static_cast<float>( static_cast<double>( ptr->_frameCountAccumulator ) / ptr->_frameDurationAccumulator );
    }

    [[nodiscard]]
    static auto minMaxFrameDuration() -> std::array<double, 2> {
        const auto* ptr = Time::ptr();

        return { ptr->_minFrameDuration, ptr->_maxFrameDuration };
    }

    static auto resetAccumulators() -> void {
        auto* ptr = Time::ptr();

        ptr->_frameCountAccumulator = 0;
        ptr->_frameDurationAccumulator = 0.0;

        ptr->_minFrameDuration = std::numeric_limits<double>::max();
        ptr->_maxFrameDuration = 0.0;
    }

    // Renderer/network isolation (ironwail host_netinterval parity). The
    // accumulator is dormant until a tick body exists, nothing consumes it
    // yet.
    static auto setNetInterval( double interval ) -> void {
        auto* ptr = Time::ptr();

        ptr->_netInterval = interval;
    }

    [[nodiscard]]
    static auto netInterval() -> double {
        const auto* ptr = Time::ptr();

        return ptr->_netInterval;
    }

    // Accumulates the clamped frame delta for the future server tick gate,
    // isolation off means nothing is accumulated.
    static auto accumulateNetTime( double dt ) -> void {
        auto* ptr = Time::ptr();

        if ( ptr->_netInterval > 0.0 ) {
            ptr->_netAccumTime += std::clamp( dt, 0.0, 0.2 );
        }
    }

    // Tick gate: true when enough net time was accumulated.
    [[nodiscard]]
    static auto netTickDue() -> bool {
        const auto* ptr = Time::ptr();

        return ptr->_netAccumTime >= ptr->_netInterval;
    }

    // Swaps the render frame time to the tick step and drains the
    // accumulator, returns the tick step.
    static auto beginNetTick() -> double {
        auto* ptr = Time::ptr();

        if ( ptr->_netInterval > 0.0 ) {
            ptr->_savedFrameTime = ptr->_frameTime;
            ptr->_frameTime = std::max( ptr->_netAccumTime, ptr->_netInterval );
            ptr->_netAccumTime -= ptr->_frameTime;
        } else {
            ptr->_netAccumTime -= ptr->_netInterval;
        }

        return ptr->_frameTime;
    }

    // Restores the render frame time saved by beginNetTick.
    static auto endNetTick() -> void {
        auto* ptr = Time::ptr();

        if ( ptr->_netInterval > 0.0 ) {
            ptr->_frameTime = ptr->_savedFrameTime;
        }
    }

private:
    explicit Time() {
        // Initialize consistent with other manager like classes.
    }

    ~Time() = default;

private:
    inline static std::atomic<Time*> _instance{ nullptr };
    inline static std::once_flag _initFlag;
    inline static bool _initSuccess{ false };

private:
    // Time accounting, all values in seconds.
    double _realTime{};
    double _oldRealTime{};
    double _frameTime{};
    double _rawFrameTime{};

    // Renderer/network isolation accumulator.
    double _netInterval{ 1.0 / 72.0 };
    double _netAccumTime{};
    double _savedFrameTime{};

    // Frame statistics accumulators.
    size_t _frameCountAccumulator{};
    double _frameDurationAccumulator{};
    double _minFrameDuration{ std::numeric_limits<double>::max() };
    double _maxFrameDuration{};
};

}  // namespace tire
