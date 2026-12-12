
module;

#include <cstdint>
#include <coroutine>
#include <utility>

#include <uv.h>

export module io : timer;

import : scheduler;
import : awaitablestate;

namespace tire {

// ======================================================================================
// ==================== TimeoutResult ===================================================
// ======================================================================================

export struct TimeoutResult {
    UVStatus _status{ UVStatus::OK };
};

// ======================================================================================
// ==================== TimeoutAwaitable ================================================
// ======================================================================================

export struct TimeoutAwaitable final : AwaitableState<TimeoutResult> {
    TimeoutAwaitable( Scheduler* scheduler, uint64_t timeout )
        : _scheduler{ scheduler }
        , _timeout{ timeout } {
        //
    }

    TimeoutAwaitable( const TimeoutAwaitable& other ) = delete;
    TimeoutAwaitable( TimeoutAwaitable&& other ) = delete;

    auto operator=( const TimeoutAwaitable& other ) -> TimeoutAwaitable& = delete;
    auto operator=( TimeoutAwaitable&& other ) -> TimeoutAwaitable& = delete;

    ~TimeoutAwaitable() = default;

    [[nodiscard]]
    auto await_ready() const noexcept -> bool {
        //
        return false;
    }

    auto await_suspend( std::coroutine_handle<> coroutine ) noexcept -> void {
        _coroutine = coroutine;

        _scheduler->schedule( [this]( uv_loop_t* loop ) -> void {
            //
            const auto initStatus = static_cast<UVStatus>( uv_timer_init( loop, &_timer ) );
            if ( initStatus != UVStatus::OK ) {
                const auto coroutine = complete( initStatus );
                if ( coroutine ) {
                    coroutine.resume();
                }
                return;
            }

            _initialized = true;
            _timer.data = this;

            const auto startStatus = static_cast<UVStatus>( uv_timer_start(
                &_timer,
                []( uv_timer_t* timer ) -> void {
                    //
                    auto* awaitable = static_cast<TimeoutAwaitable*>( timer->data );
                    awaitable->close( UVStatus::OK );
                },
                _timeout, 0 ) );
            if ( startStatus != UVStatus::OK ) {
                close( startStatus );
            }
        } );
    }

    [[nodiscard]]
    auto await_resume() const noexcept -> UVStatus {
        //
        return _result._status;
    }

    auto close( UVStatus status ) -> void {
        if ( _closing || _completed ) {
            return;
        }

        _closing = true;
        _result._status = status;
        uv_timer_stop( &_timer );
        uv_close( reinterpret_cast<uv_handle_t*>( &_timer ), []( uv_handle_t* handle ) -> void {
            auto* awaitable = static_cast<TimeoutAwaitable*>( handle->data );
            handle->data = nullptr;
            awaitable->_initialized = false;

            const auto coroutine = awaitable->complete( awaitable->_result._status );
            if ( coroutine ) {
                coroutine.resume();
            }
        } );
    }

    Scheduler* _scheduler{ nullptr };
    uv_timer_t _timer{};
    uint64_t _timeout{ 0 };

    bool _initialized{ false };
    bool _closing{ false };
};

// Sheduler methods definitions.

auto Scheduler::timeout( uint64_t timeout ) -> TimeoutAwaitable {
    //
    return TimeoutAwaitable{ this, timeout };
};

}  // namespace tire
