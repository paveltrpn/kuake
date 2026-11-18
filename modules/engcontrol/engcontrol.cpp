module;

#include <atomic>
#include <mutex>
#include <format>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

export module engcontrol : engcontrol;

import : cvar;
import : cfg;
import : cmd;
import log;

namespace tire {

// ======================================================================================
// ==================== EngControl ======================================================
// ======================================================================================

export struct EngControl final {
    EngControl( const EngControl& rhs ) = delete;
    EngControl( EngControl&& rhs ) = delete;
    auto operator=( const EngControl& rhs ) -> EngControl& = delete;
    auto operator=( EngControl&& rhs ) -> EngControl& = delete;

    static auto init( Servant* servant, const std::string& cfgRelPath = "assets/config.cfg" ) -> void {
        if ( _initSuccess ) {
            log::warning()( "Warning: Singleton already initialized. Ignoring new arguments." );
        }

        std::call_once( _initFlag, [&]() -> void {
            _instance.store( new EngControl( servant, cfgRelPath ) );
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
        EngControl::ptr()->insertBuffer( text );
    }

    static auto appendText( std::string_view text ) -> void {
        EngControl::ptr()->appendBuffer( text );
    }

    static auto executeText( std::string_view text ) -> void {
        EngControl::appendText( text );

        EngControl::parseAndDispath();
    }

    static auto insertText( const std::string& text ) -> void {
        EngControl::insertText( static_cast<std::string_view>( text ) );
    }

    static auto appendText( const std::string& text ) -> void {
        EngControl::appendText( static_cast<std::string_view>( text ) );
    }

    static auto executeText( const std::string& text ) -> void {
        EngControl::executeText( static_cast<std::string_view>( text ) );
    }

    [[nodiscard]]
    static auto basePath() -> std::filesystem::path {
        //
        return EngControl::instance()._basePath;
    }

private:
    explicit EngControl( Servant* servant, const std::string& cfgRelPath = "assets/config.cfg" )
        : _basePath{ std::filesystem::canonical( "/proc/self/exe" ).parent_path().parent_path() } {
        //

        // Initialize consistent with other manager like classes.
        _cvarm = std::make_unique<CVarManager>();
        _cmdm = std::make_unique<CmdManager>();

        _servant = servant;

        const auto path = std::filesystem::path{ _basePath / cfgRelPath };

        auto file = std::ifstream{ path };

        if ( !file.is_open() ) {
            throw std::runtime_error( std::format( "file not found: {}\n", path.string() ) );
        }

        std::stringstream strings{};
        strings << file.rdbuf();
        const auto content = strings.str();

        appendBuffer( content );

        parse();
        registerPendingCvars();
        dispath();
    }

    ~EngControl() = default;

    auto insertBuffer( std::string_view text ) -> void {
        _cbuf.insert( _cbuf.begin(), text.begin(), text.end() );
    }

    auto appendBuffer( std::string_view text ) -> void {
        _cbuf.insert( _cbuf.end(), text.begin(), text.end() );
    }

    // Parse command buffer. There can be a whole freshly loaded
    // config file or single command from console.
    auto parse() -> void {
        try {
            const auto parser = CfgParser{ std::string_view{ _cbuf.data(), _cbuf.size() } };

            _pending = parser.commands();
        } catch ( const std::runtime_error& e ) {
            log::error()( "engcontrol parse error\n{}", e.what() );
        }

        _cbuf.clear();
    }

    // Dispath exection to manager - change a particular cvar (and maybe do callback)
    // or execute a command.
    auto dispath() -> void {
        for ( const auto& command : _pending ) {
            if ( _cvarm->exists( command._name ) ) {
                if ( command._args.empty() ) {
                    log::info()( "\"{}\" is: {}", command._name, _cvarm->string( command._name ) );
                } else {
                    _cvarm->setString( command._name, command._args.front(), _servant );
                }

                continue;
            }

            if ( _cmdm->exists( command._name ) ) {
                _cmdm->execute( command._name, _servant );

                continue;
            }

            log::warning()( "unknown command \"{}\"", command._name );
        }

        _pending.clear();
    }

    // Init only pass: config file commands that are neither a registered cvar
    // nor a registered cmd become the first cvars.
    auto registerPendingCvars() -> void {
        for ( const auto& command : _pending ) {
            if ( command._args.empty() ) {
                continue;
            }

            if ( _cvarm->exists( command._name ) ) {
                continue;
            }

            if ( _cmdm->exists( command._name ) ) {
                continue;
            }

            _cvarm->registerVar( command._name, command._args.front(),
                                 static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) |
                                     static_cast<uint32_t>( CVarFlags::CVAR_USERDEFINED ) );
        }
    }

private:
    inline static std::atomic<EngControl*> _instance{ nullptr };
    inline static std::once_flag _initFlag;
    inline static bool _initSuccess{ false };

private:
    std::filesystem::path _basePath{};

    std::vector<char> _cbuf{};

    CfgCommandList _pending{};

    Servant* _servant{ nullptr };

    std::unique_ptr<CVarManager> _cvarm{};
    std::unique_ptr<CmdManager> _cmdm{};
};

}  // namespace tire
