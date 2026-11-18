module;

#include <print>
#include <atomic>
#include <mutex>
#include <format>
#include <filesystem>

export module engcontrol : engcontrol;

import : cvar;
import : cmd;

namespace tire {

// ======================================================================================
// ==================== EngControl ======================================================
// ======================================================================================

struct EngControl final {
    EngControl( const EngControl& rhs ) = delete;
    EngControl( EngControl&& rhs ) = delete;
    auto operator=( const EngControl& rhs ) -> EngControl& = delete;
    auto operator=( EngControl&& rhs ) -> EngControl& = delete;

    static auto init() -> void {
        if ( _initSuccess ) {
            std::println( "Warning: Singleton already initialized. Ignoring new arguments." );
        }

        std::call_once( _initFlag, [&]() -> void {
            _instance.store( new EngControl() );
            _initSuccess = true;
        } );
    }

    [[nodiscard]]
    static auto instance() -> EngControl& {
        const auto ptr = _instance.load();

        if ( !ptr ) {
            throw std::runtime_error(
                "EngControl singleton must be initialized via init() before calling getInstance()." );
        }
        return *ptr;
    }

    [[nodiscard]]
    static auto cvar() -> CVarManager& {
        //
        return EngControl::instance()._cvarm;
    }

    [[nodiscard]]
    static auto cmd() -> CmdManager& {
        return EngControl::instance()._cmdm;
    }

    // TODO: make static, work trough instance().
    [[nodiscard]]
    auto basePath() const -> std::filesystem::path {
        //
        return _basePath;
    }

private:
    explicit EngControl()
        : _basePath{ std::filesystem::canonical( "/proc/self/exe" ).parent_path().parent_path() } {
        //
    }

    ~EngControl() = default;

private:
    inline static std::atomic<EngControl*> _instance{ nullptr };
    inline static std::once_flag _initFlag;
    inline static bool _initSuccess{ false };

private:
    std::filesystem::path _basePath{};

    CVarManager _cvarm{};
    CmdManager _cmdm{};
};

}  // namespace tire
