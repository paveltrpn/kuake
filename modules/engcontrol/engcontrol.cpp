module;

#include <cstddef>
#include <print>
#include <atomic>
#include <mutex>
#include <format>
#include <filesystem>
#include <memory>
#include <string_view>

export module engcontrol : engcontrol;

import : cvar;
import : cmd;

namespace tire {

// ======================================================================================
// ==================== EngControl ======================================================
// ======================================================================================

export struct EngControl final {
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
    static auto ptr() -> EngControl* {
        const auto ptr = _instance.load();

        if ( !ptr ) {
            throw std::runtime_error(
                "EngControl singleton must be initialized via init() before retrieving a instance." );
        }

        return ptr;
    }

    [[nodiscard]]
    static auto instance() -> EngControl& {
        return *EngControl::ptr();
    }

    [[nodiscard]]
    static auto cvar() -> CVarManager* {
        //
        return EngControl::instance()._cvarm.get();
    }

    [[nodiscard]]
    static auto cmd() -> CmdManager* {
        return EngControl::instance()._cmdm.get();
    }

    static auto parseAndDispath() -> void {
        //
        auto ptr = EngControl::ptr();

        // No incoming commands.
        if ( ptr->_cbuf.empty() ) {
            return;
        }

        ptr->parse();
        ptr->dispath();
    }

    static auto insertText( std::string_view text ) -> void {
        //
    }

    static auto appendText( std::string_view text ) -> void {
        //
    }

    static auto executeText( std::string_view text ) -> void {
        //
    }

    static auto insertText( const std::string& text ) -> void {
        //
        insertText( text );
    }

    static auto appendText( const std::string& text ) -> void {
        //
        appendText( text );
    }

    static auto executeText( const std::string& text ) -> void {
        //
        executeText( text );
    }

    // TODO: make static, work trough instance().
    [[nodiscard]]
    auto basePath() const -> std::filesystem::path {
        //
        return _basePath;
    }

private:
    explicit EngControl( std::optional<std::string> cfgPath = std::nullopt )
        : _basePath{ std::filesystem::canonical( "/proc/self/exe" ).parent_path().parent_path() } {
        //

        // Initialize consistent with other manager like classes.
        _cvarm = std::make_unique<CVarManager>();
        _cmdm = std::make_unique<CmdManager>();

        if ( cfgPath.has_value() ) {
            // TODO: load a already readed cfg file into string,
            // parse and execute.
            //
            // return
        }

        // If no cfg file provided create one based on already rgistered cvars and commans.
    }

    ~EngControl() = default;

    // Parse command buffer. There can be a whole freshly loaded
    // config file or single command from console.
    auto parse() -> void {
        //
    }

    // Dispath exection to manager - change a particular cvar (and maybe do callback)
    // or execute a command.
    auto dispath() -> void {
        //
    }

private:
    inline static std::atomic<EngControl*> _instance{ nullptr };
    inline static std::once_flag _initFlag;
    inline static bool _initSuccess{ false };

private:
    std::filesystem::path _basePath{};

    std::vector<char> _cbuf{};

    std::unique_ptr<CVarManager> _cvarm{};
    std::unique_ptr<CmdManager> _cmdm{};
};

}  // namespace tire
