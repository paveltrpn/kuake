
module;

#include <coroutine>
#include <string>
#include <utility>

#include <uv.h>

export module io : filesystemwatch;

import : scheduler;
import : awaitablestate;

namespace tire {

auto eventCallback( uv_fs_event_t* handle, const char* filename, int events, int status ) -> void;

// ======================================================================================
// ==================== FileWatchResult =================================================
// ======================================================================================

export struct FileWatchResult {
    UVStatus _status{ UVStatus::OK };
    int _events{ 0 };
};

// ======================================================================================
// ==================== FileWatchAwaitable ==============================================
// ======================================================================================

export struct FileWatchAwaitable final : AwaitableState<FileWatchResult> {
    FileWatchAwaitable( Scheduler* scheduler, std::string path )
        : _scheduler{ scheduler }
        , _path{ std::move( path ) } {
        //
    }

    FileWatchAwaitable( const FileWatchAwaitable& other ) = delete;
    FileWatchAwaitable( FileWatchAwaitable&& other ) = delete;

    auto operator=( const FileWatchAwaitable& other ) -> FileWatchAwaitable& = delete;
    auto operator=( FileWatchAwaitable&& other ) -> FileWatchAwaitable& = delete;

    ~FileWatchAwaitable() = default;

    [[nodiscard]]
    auto await_ready() const noexcept -> bool {
        //
        return false;
    }

    auto await_suspend( std::coroutine_handle<> coroutine ) noexcept -> void {
        _coroutine = coroutine;

        _scheduler->schedule( [this]( uv_loop_t* loop ) -> void {
            //
            const auto initStatus = static_cast<UVStatus>( uv_fs_event_init( loop, &_watcher ) );
            if ( initStatus != UVStatus::OK ) {
                const auto coroutine = complete( initStatus );
                if ( coroutine ) {
                    coroutine.resume();
                }
                return;
            }

            _initialized = true;
            _watcher.data = this;

            const auto startStatus = static_cast<UVStatus>( uv_fs_event_start( &_watcher, eventCallback, _path.c_str(), 0 ) );
            if ( startStatus != UVStatus::OK ) {
                close( startStatus );
            }
        } );
    }

    [[nodiscard]]
    auto await_resume() const noexcept -> FileWatchResult {
        //
        return _result;
    }

    auto close( UVStatus status ) -> void {
        if ( _closing || _completed ) {
            return;
        }

        _closing = true;
        _result._status = status;
        uv_fs_event_stop( &_watcher );
        uv_close( reinterpret_cast<uv_handle_t*>( &_watcher ), []( uv_handle_t* handle ) -> void {
            auto* awaitable = static_cast<FileWatchAwaitable*>( handle->data );
            handle->data = nullptr;
            awaitable->_initialized = false;

            const auto coroutine = awaitable->complete( awaitable->_result._status );
            if ( coroutine ) {
                coroutine.resume();
            }
        } );
    }

    Scheduler* _scheduler{ nullptr };
    std::string _path{};
    uv_fs_event_t _watcher{};

    bool _initialized{ false };
    bool _closing{ false };
};

// Sheduler methods definitions.

auto Scheduler::watchFile( const std::string& path ) -> FileWatchAwaitable {
    //
    return FileWatchAwaitable{ this, path };
}

// Callbacks.

auto eventCallback( uv_fs_event_t* handle, const char*, int events, int status ) -> void {
    //
    auto* awaitable = static_cast<FileWatchAwaitable*>( handle->data );
    if ( awaitable->_closing || awaitable->_completed ) {
        return;
    }

    awaitable->_result._events = events;
    awaitable->close( static_cast<UVStatus>( status ) );
}

}  // namespace tire
