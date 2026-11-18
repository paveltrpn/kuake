module;

#include <string>
#include <string_view>
#include <unordered_map>
#include <cstdint>
#include <functional>

export module engcontrol : cvar;

import : servant;

namespace tire {

enum class CVarFlags {
    CVAR_NONE = 0,
    CVAR_ARCHIVE = ( 1U << 0 ),     // if set, causes it to be saved to config
    CVAR_NOTIFY = ( 1U << 1 ),      // changes will be broadcasted to all players (q1)
    CVAR_SERVERINFO = ( 1U << 2 ),  // added to serverinfo will be sent to clients (q1/net_dgrm.c and qwsv)
    CVAR_USERINFO = ( 1U << 3 ),    // added to userinfo, will be sent to server (qwcl)
    CVAR_CHANGED = ( 1U << 4 ),
    CVAR_ROM = ( 1U << 6 ),
    CVAR_LOCKED = ( 1U << 8 ),        // locked temporarily
    CVAR_REGISTERED = ( 1U << 10 ),   // the var is added to the list of variables
    CVAR_CALLBACK = ( 1U << 16 ),     // var has a callback
    CVAR_USERDEFINED = ( 1U << 17 ),  // cvar was created by the user/mod, and needs to be saved a bit differently.
    CVAR_AUTOCVAR = ( 1U << 18 ),     // cvar changes need to feed back to qc global changes.
};

using CVarCallbackType = std::function<void( Servant* )>;

struct CVarSct {
    std::string _name;
    std::string _string;
    uint32_t _flags;
    float _value;
    std::string _defaultString;  //johnfitz -- remember defaults for reset function
    CVarCallbackType _callback;
    // cvarcompletion_t completion;
    // struct cvar_s* next; // not used in this design
};

// ======================================================================================
// ==================== CVarManager =====================================================
// ======================================================================================

struct CVarManager {
    CVarManager() {
        // TODO: init cvars, keep quake naming exaclty, all quake cvars must register here.
    }

    // Get only cahced value.
    [[nodiscard]]
    auto value( std::string_view varName ) -> float {
        //
    }

    // Get more data but not cached.
    [[nodiscard]]
    auto varData( std::string_view varName ) -> std::tuple<std::string, CVarFlags, std::string> {
        //
    }

    auto replaceCallback( std::string_view varName, CVarCallbackType cb ) -> void {
        //
    }

private:
    std::unordered_map<std::string_view, CVarSct> _cvars{};
};

}  // namespace tire
