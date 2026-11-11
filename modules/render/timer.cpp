module;

#include <array>
#include <chrono>
#include <limits>
#include <type_traits>

#define TO_SECOND 0.000001

export module render : timer;

namespace tire {

// ============================================================================
// =================== Timer ==================================================
// ============================================================================

export struct Timer final {
    Timer();

    Timer( const Timer& other ) = delete;
    Timer( Timer&& other ) = delete;

    Timer& operator=( const Timer& other ) = delete;
    Timer& operator=( Timer&& other ) = delete;

    ~Timer() = default;

    /*
     * @return - frame time in microseconds
    **/
    [[nodiscard]]
    long long frameDuration() const;
    [[nodiscard]]
    float floatFrameDuration() const;

    [[nodiscard]]
    double doubleFrameDuration() const;

    template <typename T>
        requires std::is_same_v<float, T> || std::is_same_v<double, T>
    [[nodiscard]]
    T frameDuration() {
        return static_cast<T>( _frameDuration ) * static_cast<T>( TO_SECOND );
    }

    [[nodiscard]]
    long long averageFrameDuration() const;

    [[nodiscard]]
    float framesPerSecond() const;

    [[nodiscard]]
    std::array<long long, 2> minMaxFrameDuration() const;

    void resetAccumulators();

    // Called every frame
    void update();

private:
    std::chrono::steady_clock _timer;
    std::chrono::time_point<decltype( _timer )> _lastTimePoint{};
    // In microseconds - 1/1000000s
    long long _frameDuration{};

    long long _frameCountAccumulator{};
    long long _frameDurationAccumulator{};
    long long _minFrameDuration{ std::numeric_limits<long long>::max() };
    long long _maxFrameDuration{};
};

Timer::Timer() {
    //
    _lastTimePoint = _timer.now();
}

/*
     * @return - frame time in microseconds
    **/
long long Timer::frameDuration() const {
    return _frameDuration;
}

float Timer::floatFrameDuration() const {
    return static_cast<float>( _frameDuration ) * TO_SECOND;
}

double Timer::doubleFrameDuration() const {
    return static_cast<double>( _frameDuration ) * TO_SECOND;
}

long long Timer::averageFrameDuration() const {
    return _frameDurationAccumulator / _frameCountAccumulator;
}

float Timer::framesPerSecond() const {
    return static_cast<float>( _frameCountAccumulator ) /
           ( static_cast<float>( _frameDurationAccumulator ) * TO_SECOND );
}

std::array<long long, 2> Timer::minMaxFrameDuration() const {
    return { _minFrameDuration, _maxFrameDuration };
}

void Timer::resetAccumulators() {
    //
    _frameDurationAccumulator = _frameCountAccumulator = 0;

    //
    _minFrameDuration = std::numeric_limits<long long>::max();
    _maxFrameDuration = 0;
}

// Called every frame
void Timer::update() {
    // Frame time calculation.
    // Time elapsed between two calls of this function.
    const auto newTimePoint_ = _timer.now();
    const auto duration = std::chrono::duration_cast<std::chrono::microseconds>( newTimePoint_ - _lastTimePoint );
    _frameDuration = duration.count();
    _lastTimePoint = newTimePoint_;

    // Get minimal and maximal frametime
    if ( ( _frameDuration - _minFrameDuration ) < 0 ) {
        _minFrameDuration = _frameDuration;
    } else if ( ( _frameDuration - _maxFrameDuration ) > 0 ) {
        _maxFrameDuration = _frameDuration;
    }

    // Update accumulators.
    ++_frameCountAccumulator;
    // Will it overflow?
    _frameDurationAccumulator += _frameDuration;
}

}  // namespace tire
