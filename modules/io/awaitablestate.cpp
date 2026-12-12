
module;

#include <coroutine>
#include <utility>

export module io : awaitablestate;

namespace tire {

// ======================================================================================
// ==================== AwaitableState ==================================================
// ======================================================================================

// TODO: Clearify result type, introduce a type hieararchy and place concept here, or something...

export template <typename Result>
struct AwaitableState {
    using StatusType = decltype( Result::_status );

    auto complete( StatusType status ) -> std::coroutine_handle<> {
        if ( _completed ) {
            return {};
        }

        _completed = true;
        _result._status = status;

        return std::exchange( _coroutine, nullptr );
    }

public:
    std::coroutine_handle<> _coroutine{};
    Result _result{};
    bool _completed{ false };
};

}  // namespace tire
