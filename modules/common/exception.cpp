module;

#include <stdexcept>
#include <string>
#include <concepts>

export module common : exception;

namespace tire::exception {

export enum class ErrCode {
    //
    UNDEIFNED,
    COMMON,
    RENDER,
    NETWORK,
    RESOURCE
};

export struct fatal final : std::runtime_error {
    fatal( std::string msg )
        : std::runtime_error{ msg } {
        //
    }
};

export struct bad_value final : std::runtime_error {
    bad_value( std::string msg, ErrCode code )
        : std::runtime_error{ msg }
        , _code{ code } {
        //
    }

    [[nodiscard]]
    auto code() const noexcept -> ErrCode {
        //
        return _code;
    }

private:
    ErrCode _code{ ErrCode::UNDEIFNED };
};

template <typename F>
concept MessageFactory = std::invocable<F> && ( std::convertible_to<std::invoke_result_t<F>, std::string> ||
                                                std::convertible_to<std::invoke_result_t<F>, std::string_view> );

export template <MessageFactory FUNC>
auto require( bool condition, FUNC&& func, exception::ErrCode code = exception::ErrCode::UNDEIFNED ) -> void {
    //

    if ( !condition ) [[unlikely]] {
        auto&& s = std::forward<FUNC>( func )();
        throw exception::bad_value{ std::string{ s }, code };
    }
}

export template <MessageFactory FUNC>
auto assert( bool condition, FUNC&& func ) -> void {
    //

    if ( !condition ) [[unlikely]] {
        auto&& s = std::forward<FUNC>( func )();
        throw exception::fatal{ std::string{ s } };
    }
}

}  // namespace tire::exception
