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

export module engcontrol : enginecontrol;

import : cvar;
import : cmd;

namespace tire {

constexpr auto d_maxArgs = int32_t{ 80 };

// A parsed token plus the rest of the input after it.
struct ParsedToken {
    std::string_view _token;
    std::string_view _rest;
};

// ======================================================================================
// ==================== EngineControl ======================================================
// ======================================================================================

export struct EngineControl final {
    EngineControl( const EngineControl& rhs ) = delete;
    EngineControl( EngineControl&& rhs ) = delete;
    auto operator=( const EngineControl& rhs ) -> EngineControl& = delete;
    auto operator=( EngineControl&& rhs ) -> EngineControl& = delete;

    static auto init( const std::string& cfgRelPath = "assets/config.cfg" ) -> void {
        if ( _initSuccess ) {
            // NOTE: warning
            std::println( "Warning: Singleton already initialized. Ignoring new arguments." );
        }

        std::call_once( _initFlag, [&]() -> void {
            _instance.store( new EngineControl( cfgRelPath ) );
            _initSuccess = true;
        } );
    }

    [[nodiscard]]
    static auto ptr() -> EngineControl* {
        const auto ptr = _instance.load();

        if ( !ptr ) {
            throw std::runtime_error(
                "EngineControl singleton must be initialized via init() before retrieving a instance." );
        }

        return ptr;
    }

    [[nodiscard]]
    static auto instance() -> EngineControl& {
        return *EngineControl::ptr();
    }

    [[nodiscard]]
    static auto cvar() -> CVarManager* {
        //
        return EngineControl::instance()._cvarm.get();
    }

    [[nodiscard]]
    static auto cmd() -> CmdManager* {
        return EngineControl::instance()._cmdm.get();
    }

    // Adds command text at the end of the buffer (quake Cbuf_AddText parity).
    static auto addText( std::string_view text ) -> void {
        //
        EngineControl::ptr()->addTextImpl( text );
    }

    // Adds command text at the front of the buffer with a newline appended
    // (quake Cbuf_InsertText parity).
    static auto insertText( std::string_view text ) -> void {
        //
        EngineControl::ptr()->insertTextImpl( text );
    }

    // Drains the command buffer line by line until it is empty or a wait
    // command was hit (quake Cbuf_Execute parity).
    static auto execute() -> void {
        //
        EngineControl::ptr()->executeImpl();
    }

    static auto execute(std::string_view text) -> void {
        //
        const auto eg = EngineControl::ptr();
        eg->addTextImpl(text);
        eg->executeImpl();
    }

    // Executes one complete command line with the given source.
    static auto executeString( std::string_view text, CmdSource source ) -> bool {
        //
        return EngineControl::ptr()->executeStringImpl( text, source );
    }

    static auto addCommand( std::string_view name, CmdCallbackType cb, CmdSource source = CmdSource::COMMAND )
        -> CmdFunctionSct* {
        //
        return EngineControl::ptr()->addCommandImpl( name, std::move( cb ), source );
    }

    static auto registerVariable( CVarSct* var ) -> void {
        //
        EngineControl::ptr()->registerVariableImpl( var );
    }

    static auto create( std::string_view name, const char* value ) -> CVarSct* {
        //
        return EngineControl::ptr()->createImpl( name, value );
    }

    [[nodiscard]]
    static auto argc() -> size_t {
        //
        return EngineControl::ptr()->_argv.size();
    }

    [[nodiscard]]
    static auto argv( size_t index ) -> std::string_view {
        if ( index >= EngineControl::ptr()->_argv.size() ) {
            return {};
        }

        return EngineControl::ptr()->_argv[index];
    }

    [[nodiscard]]
    static auto args() -> std::string_view {
        //
        return EngineControl::ptr()->_args;
    }

    // Returns the position (1 to argc-1) in the command's argument list where
    // the given parameter appears, or 0 if not present (quake Cmd_CheckParm).
    [[nodiscard]]
    static auto checkParm( std::string_view parm ) -> size_t {
        for ( size_t i = 1; i < EngineControl::argc(); ++i ) {
            if ( iequals( parm, EngineControl::argv( i ) ) ) {
                return i;
            }
        }

        return 0;
    }

    [[nodiscard]]
    static auto basePath() -> std::filesystem::path {
        //
        return EngineControl::instance()._basePath;
    }

private:
    explicit EngineControl( const std::string& cfgRelPath = "assets/config.cfg" )
        : _basePath{ std::filesystem::canonical( "/proc/self/exe" ).parent_path().parent_path() } {
        //

        // Initialize cvar`s manager. Manager itself add some variables.
        _cvarm = std::make_unique<CVarManager>();
        _cvarm->init();

        // Initialize console commands manager.
        _cmdm = std::make_unique<CmdManager>();

        // Built-in commands.
        addCommandImpl(
            "wait",
            [this]( const CmdArgs& args ) -> void {
                //
                _wait = true;
            },
            CmdSource::COMMAND );

        addCommandImpl(
            "echo",
            []( const CmdArgs& args ) -> void {
                auto message = std::string{};

                for ( size_t i = 1; i < args._argv.size(); ++i ) {
                    if ( i > 1 ) {
                        message.append( " " );
                    }

                    message.append( args._argv[i] );
                }

                // NOTE: info
                std::println( "{}", message );
            },
            CmdSource::COMMAND );

        // Load default kauke config and execute it.
        const auto path = std::filesystem::path{ _basePath / cfgRelPath };

        auto file = std::ifstream{ path };

        if ( file.is_open() ) {
            std::stringstream strings{};
            strings << file.rdbuf();
            const auto content = strings.str();

            addTextImpl( content );

            executeImpl();
        } else {
            // NOTE: warning
            std::println( "config file not found: {}, default cvar values used", path.string() );
        }

        // TODO: in later add code to create a default config from existing cvars.
    }

    ~EngineControl() = default;

    auto addTextImpl( std::string_view text ) -> void {
        //
        _cbuf.append( text );
    }

    // quake Cbuf_InsertText parity: text + "\n" placed at the buffer front.
    auto insertTextImpl( std::string_view text ) -> void {
        auto prepared = std::string{ text };

        prepared.append( "\n" );

        _cbuf.insert( 0, prepared );
    }

    // quake Cbuf_Execute parity: split the buffer into single command lines
    // on ';' (outside quotes and comments) or '\n' and execute them one by
    // one. The text is erased before execution, commands can insert data at
    // the beginning of the buffer.
    auto executeImpl() -> void {
        while ( ( !_cbuf.empty() ) && ( !_wait ) ) {
            // find a \n or ; line break
            auto quotes = size_t{ 0 };
            auto comment = false;
            auto i = size_t{ 0 };

            while ( i < _cbuf.size() ) {
                const auto c = _cbuf[i];

                if ( c == '"' ) {
                    ++quotes;
                }

                if ( ( c == '/' ) && ( i + 1 < _cbuf.size() ) && ( _cbuf[i + 1] == '/' ) ) {
                    comment = true;
                }

                if ( ( ( quotes & 1U ) == 0U ) && ( !comment ) && ( c == ';' ) ) {
                    break;
                }

                if ( c == '\n' ) {
                    break;
                }

                ++i;
            }

            const auto line = _cbuf.substr( 0, i );

            if ( i == _cbuf.size() ) {
                _cbuf.clear();
            } else {
                _cbuf.erase( 0, i + 1 );
            }

            // execute the command line
            executeStringImpl( line, CmdSource::COMMAND );
        }

        _wait = false;
    }

    // `Cmd_TokenizeString`
    // Parse the given string into command line tokens, the
    // raw remainder after the first token is kept in _args.
    auto tokenizeString( std::string_view text ) -> void {
        // clear the args from the last string
        _argv.clear();
        _args.clear();

        auto pos = size_t{ 0 };

        for ( ;; ) {
            // Skip whitespace up to a \n.
            while ( ( pos < text.size() ) && ( text[pos] <= ' ' ) && ( text[pos] != '\n' ) ) {
                ++pos;
            }

            // A newline separates commands in the buffer.
            if ( ( pos < text.size() ) && ( text[pos] == '\n' ) ) {
                ++pos;

                break;
            }

            if ( pos >= text.size() ) {
                return;
            }

            if ( _argv.size() == 1 ) {
                _args = text.substr( pos );
            }

            const auto parsed = parseToken( text.substr( pos ) );

            if ( !parsed.has_value() ) {
                return;
            }

            pos = text.size() - parsed->_rest.size();

            addArg( parsed->_token );
        }
    }

    auto addArg( std::string_view arg ) -> void {
        if ( _argv.size() >= d_maxArgs ) {
            return;
        }

        _argv.emplace_back( arg );
    }

    // `COM_ParseEx` (CPE_NOTRUNC) (without truncation).
    // Returns the next token and the rest of the input after
    // it, nullopt only at end of input (also for an unterminated block comment).
    static auto parseToken( std::string_view data ) -> std::optional<ParsedToken> {
        auto pos = size_t{ 0 };

        for ( ;; ) {
            // skip whitespace
            while ( ( pos < data.size() ) && ( data[pos] <= ' ' ) ) {
                ++pos;
            }

            // skip // comments
            if ( ( pos + 1 < data.size() ) && ( data[pos] == '/' ) && ( data[pos + 1] == '/' ) ) {
                while ( ( pos < data.size() ) && ( data[pos] != '\n' ) ) {
                    ++pos;
                }

                continue;
            }

            // skip /*..*/ comments
            if ( ( pos + 1 < data.size() ) && ( data[pos] == '/' ) && ( data[pos + 1] == '*' ) ) {
                pos += 2;

                while ( ( pos < data.size() ) &&
                        !( ( data[pos] == '*' ) && ( pos + 1 < data.size() ) && ( data[pos + 1] == '/' ) ) ) {
                    ++pos;
                }

                if ( pos >= data.size() ) {
                    return std::nullopt;  // unterminated comment
                }

                pos += 2;

                continue;
            }

            break;
        }

        if ( pos >= data.size() ) {
            return std::nullopt;  // end of input
        }

        // handle quoted strings specially
        if ( data[pos] == '"' ) {
            ++pos;

            const auto start = pos;

            while ( ( pos < data.size() ) && ( data[pos] != '"' ) ) {
                ++pos;
            }

            const auto token = data.substr( start, pos - start );

            if ( pos < data.size() ) {
                ++pos;  // consume the closing quote
            }

            return ParsedToken{ ._token = token, ._rest = data.substr( pos ) };
        }

        // parse single characters
        const auto c = data[pos];

        if ( ( c == '{' ) || ( c == '}' ) || ( c == '(' ) || ( c == ')' ) || ( c == '\'' ) || ( c == ':' ) ) {
            return ParsedToken{ ._token = data.substr( pos, 1 ), ._rest = data.substr( pos + 1 ) };
        }

        // parse a regular word
        const auto start = pos;

        for ( ;; ) {
            ++pos;

            if ( pos >= data.size() ) {
                break;
            }

            const auto next = data[pos];

            // commented out the check for ':' so that ip:port works
            if ( ( next == '{' ) || ( next == '}' ) || ( next == '(' ) || ( next == ')' ) || ( next == '\'' ) ) {
                break;
            }

            if ( next <= ' ' ) {
                break;
            }
        }

        return ParsedToken{ //
                            ._token = data.substr( start, pos - start ),
                            ._rest = data.substr( pos ) };
    }

    // `Cmd_ExecuteString`
    // Tokenize and dispatch one complete command
    // line, gated by the command source.
    auto executeStringImpl( std::string_view text, CmdSource source ) -> bool {
        _source = source;

        tokenizeString( text );

        // Execute the command line.
        if ( _argv.empty() ) {
            return true;  // no tokens
        }

        // At this point command string already tokenized and command args are valid.
        const auto cmdArgs = CmdArgs{ //
                                      ._argc = _argv.size(),
                                      ._argv = std::span{ _argv },
                                      ._args = _args };

        // Check functions.
        for ( const auto& command : _cmdm->commands() ) {
            if ( !iequals( _argv[0], command->_name ) ) {
                continue;
            }

            if ( ( source == CmdSource::CLIENT ) && ( command->_srctype != CmdSource::CLIENT ) ) {
                // NOTE: debug
                std::println( "client tried to {}", text );

                return true;
            }

            if ( ( source == CmdSource::COMMAND ) && ( command->_srctype == CmdSource::SERVER ) ) {
                continue;  // src_command can execute anything but server commands
            }

            if ( ( source == CmdSource::SERVER ) && ( command->_srctype != CmdSource::SERVER ) ) {
                continue;  // src_server may only execute server commands
            }

            if ( command->_function ) {
                // NOTE: Command callback call here!
                command->_function( cmdArgs );
            } else {
                // NOTE: warning
                std::println( "command \"{}\" has no function bound", _argv[0] );
            }

            return true;
        }

        if ( source == CmdSource::CLIENT ) {
            // NOTE: debug
            std::println( "client tried to {}", text );

            return false;
        }

        if ( source != CmdSource::COMMAND ) {
            return false;
        }

        // check cvars
        if ( !cvarCommand() ) {
            // NOTE: warning
            std::println( "unknown command \"{}\"", _argv[0] );
        }

        return true;
    }

    // `Cvar_Command`
    // Handles variable inspection and changing
    // from the console.
    auto cvarCommand() -> bool {
        const auto var = _cvarm->findVar( _argv[0] );

        if ( var == nullptr ) {
            return false;
        }

        // perform a variable print or set
        if ( _argv.size() == 1 ) {
            if ( var->_defaultString.empty() ) {
                // NOTE: info
                std::println( "\"{}\" is \"{}\"", var->_name, var->_string );
            } else if ( var->_string == var->_defaultString ) {
                // NOTE: info
                std::println( "\"{}\" is \"{}\" (default)", var->_name, var->_string );
            } else {
                // NOTE: info
                std::println( "\"{}\" is \"{}\" (default: \"{}\")", var->_name, var->_string, var->_defaultString );
            }

            return true;
        }

        _cvarm->set( var->_name, _argv[1] );

        return true;
    }

    auto addCommandImpl( std::string_view name, CmdCallbackType cb, CmdSource source ) -> CmdFunctionSct* {
        // fail if the command is a variable name
        if ( !_cvarm->variableString( name ).empty() ) {
            // NOTE: warning
            std::println( "cmd \"{}\" is already defined as a var", name );

            return nullptr;
        }

        return _cmdm->addCommand( name, std::move( cb ), source );
    }

    auto registerVariableImpl( CVarSct* var ) -> void {
        // check for overlap with a command
        if ( _cmdm->exists( var->_name ) ) {
            // NOTE: warning
            std::println( "cvar \"{}\" is a command", var->_name );

            return;
        }

        _cvarm->registerVariable( var );
    }

    auto createImpl( std::string_view name, const char* value ) -> CVarSct* {
        if ( _cmdm->exists( name ) ) {
            // NOTE: warning
            std::println( "cvar \"{}\" is a command", name );

            return nullptr;
        }

        return _cvarm->create( name, value );
    }

private:
    inline static std::atomic<EngineControl*> _instance{ nullptr };
    inline static std::once_flag _initFlag;
    inline static bool _initSuccess{ false };

private:
    std::filesystem::path _basePath{};

    // Command buffer, filled by addText/insertText and drained by execute.
    std::string _cbuf{};

    // Tokenized command state (quake cmd_argc/cmd_argv/cmd_args).
    std::vector<std::string> _argv{};

    std::string _args{};

    // Source of the currently executing command (quake cmd_source).
    CmdSource _source{ CmdSource::COMMAND };

    // Set by the wait command, stops the buffer drain until the next execute
    // call (quake cmd_wait, cleared per frame instead of after a net frame).
    bool _wait{ false };

    std::unique_ptr<CVarManager> _cvarm{};
    std::unique_ptr<CmdManager> _cmdm{};
};

}  // namespace tire
