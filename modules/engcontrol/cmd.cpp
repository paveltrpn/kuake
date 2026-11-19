module;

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
    auto addCommand( std::string_view name, CmdCallbackType cb, CmdSource source = CmdSource::SRC_COMMAND ) -> void {
        const auto key = std::string{ name };

        for ( const auto& command : _commands ) {
            if ( command._name == key ) {
                log::warning()( "cmd \"{}\" is already registered, keep the first one", name );

                return;
            }
        }

        auto function = CmdFunctionSct{};

        function._name = key;
        function._function = std::move( cb );
        function._srctype = source;
        function._dynamic = false;
        function._qcinterceptable = false;

        _commands.push_front( std::move( function ) );
    }

    [[nodiscard]]
    auto exists( std::string_view name ) -> bool {
        for ( const auto& command : _commands ) {
            if ( command._name == std::string{ name } ) {
                return true;
            }
        }

        return false;
    }

    // Callback invocation part is ignored in this implementation.
    auto execute( std::string_view name ) -> void {
        //
    }

private:
    std::forward_list<CmdFunctionSct> _commands{};
};

}  // namespace tire
