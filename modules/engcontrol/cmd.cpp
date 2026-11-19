module;

#include <algorithm>
#include <iterator>
#include <string>
#include <string_view>
#include <cstdint>
#include <forward_list>
#include <functional>

export module engcontrol : cmd;

import : servant;
import log;

namespace tire {

using CmdCallbackType = std::function<void( Servant* )>;

enum class CmdSource {
    SRC_CLIENT,  // came in over a net connection as a clc_stringcmd
    // host_client will be valid during this state.
    SRC_COMMAND,  // from the command buffer
    SRC_SERVER    // from a svc_stufftext
};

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
    // first one and warn.
    auto addCommand( std::string_view name, CmdCallbackType cb, CmdSource source = CmdSource::SRC_COMMAND ) -> CmdFunctionSct* {
        const auto key = std::string{ name };

        for ( const auto& command : _commands ) {
            if ( command._name == key ) {
                log::warning()( "cmd \"{}\" is already registered, keep the first one", name );

                return nullptr;
            }
        }

        auto function = CmdFunctionSct{};

        function._name = key;
        function._function = std::move( cb );
        function._srctype = source;
        function._dynamic = false;
        function._qcinterceptable = false;

        _commands.push_front( std::move( function ) );

        return &_commands.front();
    }

    auto removeCommand( std::string_view name ) -> bool {
        const auto it = std::find_if( _commands.begin(), _commands.end(), [name]( const auto& command ) -> bool {
            //
            return command._name == name;
        } );

        if ( it == _commands.end() ) {
            log::warning()( "no such cmd \"{}\", can not remove", name );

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
            return command._name == name;
        } );

        if ( it == _commands.end() ) {
            return nullptr;
        }

        return &*it;
    }

    [[nodiscard]]
    auto exists( std::string_view name ) -> bool {
        return findCommand( name ) != nullptr;
    }

    // Callback invocation part is ignored in this implementation.
    auto execute( std::string_view name ) -> void {
        //
    }

private:
    std::forward_list<CmdFunctionSct> _commands{};
};

}  // namespace tire
