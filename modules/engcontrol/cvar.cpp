module;

#include <string>
#include <string_view>
#include <unordered_map>
#include <cstdint>
#include <charconv>
#include <functional>
#include <optional>

export module engcontrol : cvar;

import : servant;
import log;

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
    std::string _defaultString;  // johnfitz -- remember defaults for reset function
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

    // Register a new cvar. If the name is already registered keep the existing
    // var and warn (quake semantics). The default value string is the source
    // of truth, the cached float value is parsed from it right away.
    auto registerVar( std::string_view name, std::string_view defaultValue, uint32_t flags = 0 ) -> void {
        const auto key = std::string{ name };

        if ( _cvars.contains( key ) ) {
            log::warning()( "cvar \"{}\" is already registered, keep the existing one", name );

            return;
        }

        auto var = CVarSct{};

        var._name = key;
        var._string = std::string{ defaultValue };
        var._defaultString = std::string{ defaultValue };
        var._flags = flags | static_cast<uint32_t>( CVarFlags::CVAR_REGISTERED );
        var._value = parseFloat( var._string );

        _cvars.emplace( std::move( key ), std::move( var ) );
    }

    [[nodiscard]]
    auto exists( std::string_view name ) -> bool {
        //
        return _cvars.contains( std::string{ name } );
    }

    // Set a new value through the string: the string is the source of truth,
    // the cached float is recomputed from it and CVAR_CHANGED is set.
    auto setString( std::string_view name, std::string_view value ) -> void {
        const auto it = _cvars.find( std::string{ name } );

        if ( it == _cvars.end() ) {
            log::warning()( "no such cvar \"{}\", can not set", name );

            return;
        }

        auto& var = it->second;

        if ( ( var._flags & static_cast<uint32_t>( CVarFlags::CVAR_ROM ) ) != 0U ) {
            log::warning()( "cvar \"{}\" is read only, can not set", name );

            return;
        }

        var._string = std::string{ value };
        var._value = parseFloat( var._string );
        var._flags |= static_cast<uint32_t>( CVarFlags::CVAR_CHANGED );
    }

    // Get only cached value.
    [[nodiscard]]
    auto value( std::string_view name ) -> float {
        const auto it = _cvars.find( std::string{ name } );

        if ( it == _cvars.end() ) {
            log::warning()( "no such cvar \"{}\", default value used", name );

            return 0.0f;
        }

        return it->second._value;
    }

    // Get integer parsed from the value string.
    [[nodiscard]]
    auto integer( std::string_view name ) -> int {
        const auto it = _cvars.find( std::string{ name } );

        if ( it == _cvars.end() ) {
            log::warning()( "no such cvar \"{}\", default value used", name );

            return 0;
        }

        const auto& raw = it->second._string;

        auto out = int{};

        const auto [ptr, ec] = std::from_chars( raw.data(), raw.data() + raw.size(), out );

        if ( ( ec != std::errc{} ) || ( ptr != raw.data() + raw.size() ) ) {
            log::warning()( "cvar \"{}\" value \"{}\" can not be converted to integer, default value used", name, raw );

            return 0;
        }

        return out;
    }

    // Get boolean parsed from the value string.
    [[nodiscard]]
    auto boolean( std::string_view name ) -> bool {
        const auto it = _cvars.find( std::string{ name } );

        if ( it == _cvars.end() ) {
            log::warning()( "no such cvar \"{}\", default value used", name );

            return false;
        }

        const auto& raw = it->second._string;

        if ( ( raw == "1" ) || ( raw == "true" ) ) {
            return true;
        }

        if ( ( raw == "0" ) || ( raw == "false" ) ) {
            return false;
        }

        log::warning()( "cvar \"{}\" value \"{}\" can not be converted to boolean, default value used", name, raw );

        return false;
    }

    // Get a copy of the value string.
    [[nodiscard]]
    auto string( std::string_view name ) -> std::string {
        const auto it = _cvars.find( std::string{ name } );

        if ( it == _cvars.end() ) {
            log::warning()( "no such cvar \"{}\", default value used", name );

            return {};
        }

        return it->second._string;
    }

    // Get more data but not cached.
    [[nodiscard]]
    auto varData( std::string_view name ) -> std::optional<CVarSct> {
        const auto it = _cvars.find( std::string{ name } );

        if ( it == _cvars.end() ) {
            log::warning()( "no such cvar \"{}\", no data returned", name );

            return std::nullopt;
        }

        return it->second;
    }

    auto replaceCallback( std::string_view name, CVarCallbackType cb ) -> void {
        //
    }

private:
    static auto parseFloat( const std::string& raw ) -> float {
        auto out = float{};

        const auto [ptr, ec] = std::from_chars( raw.data(), raw.data() + raw.size(), out );

        if ( ( ec != std::errc{} ) || ( ptr != raw.data() + raw.size() ) ) {
            return 0.0f;
        }

        return out;
    }

public:
    // Application wide cvars list.
    CVarSct _application_name{ "_application_name", "kuake", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };
    CVarSct _engine_name{ "_engine_name", "kuake", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };

    CVarSct _vid_fullscreen{ "vid_fullscreen", "0", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };
    CVarSct _vid_resizeable{ "vid_resizeable", "0", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };
    CVarSct _vid_config_x{ "vid_config_x", "1200", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };
    CVarSct _vid_config_y{ "vid_config_y", "800", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };
    CVarSct _vid_window_x{ "vid_window_x", "300", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };
    CVarSct _vid_window_y{ "vid_window_y", "300", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };
    CVarSct _vid_background_color{ "vid_background_color", "#0c0c1c",
                                   static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };
    CVarSct _vid_doublebuffer{ "vid_doublebuffer", "1", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };
    CVarSct _vid_frame_count{ "vid_frame_count", "3", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };
    CVarSct _vid_vsync{ "vid_vsync", "1", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };

private:
    std::unordered_map<std::string, CVarSct> _cvars{};
};

}  // namespace tire
