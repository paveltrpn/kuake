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
    src_client,  // came in over a net connection as a clc_stringcmd
    // host_client will be valid during this state.
    src_command,  // from the command buffer
    src_server    // from a svc_stufftext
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
    auto addCommand( std::string_view name, CmdCallbackType cb, CmdSource source = CmdSource::src_command ) -> void {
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

    // Invoke the stored callback with the servant passed in from EngControl.
    auto execute( std::string_view name, Servant* servant ) -> void {
        for ( const auto& command : _commands ) {
            if ( command._name == std::string{ name } ) {
                if ( command._function ) {
                    command._function( servant );
                } else {
                    log::warning()( "cmd \"{}\" has no callback", name );
                }

                return;
            }
        }

        log::warning()( "cmd \"{}\" is not registered", name );
    }

private:
    std::forward_list<CmdFunctionSct> _commands{};
};

}  // namespace tire
