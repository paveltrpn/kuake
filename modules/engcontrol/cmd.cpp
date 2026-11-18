module;

#include <string>
#include <string_view>
#include <cstdint>
#include <forward_list>
#include <functional>

export module engcontrol : cmd;

import : servant;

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
private:
    std::forward_list<CmdFunctionSct> _commands{};
};

}  // namespace tire