module;

#include <atomic>
#include <format>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <print>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

export module time : time;

namespace tire {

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

    [[nodiscard]]
    static auto sysDoubleTime() -> double {
        // TODO
    }

    static auto hostAdvanceTime( double dt ) -> void {
        // TODO
    }

    static auto sysSleep( double msec ) -> void {
        // TODO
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
};

}  // namespace tire
