module;

#include <algorithm>
#include <cctype>
#include <forward_list>
#include <functional>
#include <iterator>
#include <memory>
#include <print>
#include <span>
#include <string>
#include <string_view>

export module engcontrol : cmd;

namespace tire {

// View over the tokenized command line. Valid only during the callback
// invocation, dispatch is synchronous while EngControl's token storage is
// alive, so callbacks must not store the span, copy tokens into std::string
// if retention is needed. Kept as an aggregate, all five special members are
// implicitly defaulted.
export struct CmdArgs {
    [[nodiscard]]
    auto argc() const -> size_t {
        //
        return _argc;
    }

    // Returns an empty string_view for an out of range index, parity with
    // EngControl::argv.
    [[nodiscard]]
    auto argv( size_t index ) const -> std::string_view {
        if ( index >= _argv.size() ) {
            return {};
        }

        return _argv[index];
    }

    [[nodiscard]]
    auto args() const -> std::string_view {
        //
        return _args;
    }

    size_t _argc{};

    // View into EngControl's token vector.
    std::span<const std::string> _argv{};

    std::string_view _args{};
};

export using CmdCallbackType = std::function<void( const CmdArgs& )>;

export enum class CmdSource {
    CLIENT,   // came in over a net connection as a clc_stringcmd
              // host_client will be valid during this state.
    COMMAND,  // from the command buffer
    SERVER    // from a svc_stufftext
};

// ASCII case-insensitive comparison, quake q_strcasecmp parity.
auto iequals( std::string_view lhs, std::string_view rhs ) -> bool {
    if ( lhs.size() != rhs.size() ) {
        return false;
    }

    for ( size_t i = 0; i < lhs.size(); ++i ) {
        const auto a = std::tolower( static_cast<unsigned char>( lhs[i] ) );
        const auto b = std::tolower( static_cast<unsigned char>( rhs[i] ) );

        if ( a != b ) {
            return false;
        }
    }

    return true;
}

struct CmdFunctionSct {
    // struct cmd_function_s* next; // not used in this design
    std::string _name;
    CmdCallbackType _function;
    // xtabcommand_t completion;
    CmdSource _srctype;
    bool _dynamic;
    bool _qcinterceptable;
};

// ======================================================================================
// ==================== CmdManager ======================================================
// ======================================================================================

struct CmdManager {
    // Register a new command. If the name is already registered keep the
    // first one and warn. Entries are inserted in alphabetical order.
    auto addCommand( std::string_view name, CmdCallbackType cb, CmdSource source = CmdSource::COMMAND )
        -> CmdFunctionSct* {
        const auto key = std::string{ name };

        for ( const auto& command : _commands ) {
            if ( command->_name == key ) {
                // NOTE: warning
                std::println( "cmd \"{}\" is already registered, keep the first one", name );

                return nullptr;
            }
        }

        // insert each entry in alphabetical order
        auto prev = _commands.before_begin();

        for ( auto it = _commands.begin(); it != _commands.end(); ++it ) {
            if ( ( *it )->_name < key ) {
                prev = it;
            } else {
                break;
            }
        }

        const auto inserted = _commands.insert_after( prev, std::make_unique<CmdFunctionSct>( CmdFunctionSct{
                                                                ._name = key,
                                                                ._function = std::move( cb ),
                                                                ._srctype = source,
                                                                ._dynamic = false,
                                                                ._qcinterceptable = false,
                                                            } ) );

        return inserted->get();
    }

    auto addCommandClient( std::string_view name, CmdCallbackType cb ) -> CmdFunctionSct* {
        return addCommand( name, std::move( cb ), CmdSource::CLIENT );
    }

    auto addCommandServer( std::string_view name, CmdCallbackType cb ) -> CmdFunctionSct* {
        return addCommand( name, std::move( cb ), CmdSource::SERVER );
    }

    auto addCommandConsole( std::string_view name, CmdCallbackType cb ) -> CmdFunctionSct* {
        return addCommand( name, std::move( cb ), CmdSource::COMMAND );
    }

    auto removeCommand( std::string_view name ) -> bool {
        const auto it = std::find_if( _commands.begin(), _commands.end(), [name]( const auto& command ) -> bool {
            //
            return command->_name == name;
        } );

        if ( it == _commands.end() ) {
            // NOTE: warning
            std::println( "no such cmd \"{}\", can not remove", name );

            return false;
        }

        const auto index = std::distance( _commands.begin(), it );
        const auto prev = std::next( _commands.before_begin(), index );

        _commands.erase_after( prev );

        return true;
    }

    auto findCommand( std::string_view name ) -> CmdFunctionSct* {
        const auto it = std::find_if( _commands.begin(), _commands.end(), [name]( const auto& command ) -> bool {
            //
            return iequals( name, command->_name );
        } );

        if ( it == _commands.end() ) {
            return nullptr;
        }

        return it->get();
    }

    [[nodiscard]]
    auto exists( std::string_view name ) -> bool {
        return findCommand( name ) != nullptr;
    }

    // Read-only access to the command table, used by the dispatch scan.
    [[nodiscard]]
    auto commands() const -> const std::forward_list<std::unique_ptr<CmdFunctionSct>>& {
        //
        return _commands;
    }

private:
    std::forward_list<std::unique_ptr<CmdFunctionSct>> _commands{};
};

}  // namespace tire
