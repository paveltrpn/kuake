module;

#include <algorithm>
#include <string>
#include <string_view>
#include <forward_list>
#include <cstdint>
#include <charconv>
#include <format>
#include <functional>
#include <memory>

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
    // Get integer parsed from the value string.
    [[nodiscard]]
    auto asInteger() const -> int {
        auto out = int{};

        const auto [ptr, ec] = std::from_chars( _string.data(), _string.data() + _string.size(), out );

        if ( ( ec != std::errc{} ) || ( ptr != _string.data() + _string.size() ) ) {
            log::warning()( "cvar \"{}\" value \"{}\" can not be converted to integer, default value used", _name,
                            _string );

            return 0;
        }

        return out;
    }

    // Get boolean parsed from the value string.
    [[nodiscard]]
    auto asBoolean() const -> bool {
        if ( ( _string == "1" ) || ( _string == "true" ) ) {
            return true;
        }

        if ( ( _string == "0" ) || ( _string == "false" ) ) {
            return false;
        }

        log::warning()( "cvar \"{}\" value \"{}\" can not be converted to boolean, default value used", _name,
                        _string );

        return false;
    }

    std::string _name;
    std::string _string;
    uint32_t _flags;
    float _value;                // cached float value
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
        // Register all known cvars by pointer, keep quake naming exactly,
        // all quake cvars must register here.
        registerVariable( &_application_name );
        registerVariable( &_engine_name );

        registerVariable( &_vid_fullscreen );
        registerVariable( &_vid_resizeable );
        registerVariable( &_vid_config_x );
        registerVariable( &_vid_config_y );
        registerVariable( &_vid_window_x );
        registerVariable( &_vid_window_y );
        registerVariable( &_vid_background_color );
        registerVariable( &_vid_doublebuffer );
        registerVariable( &_vid_frame_count );
        registerVariable( &_vid_vsync );

        registerVariable( &_sensitivity );

        registerVariable( &_vk_debug_output );
        registerVariable( &_vk_validation );
        registerVariable( &_vk_validation_extra );
        registerVariable( &_vk_api_dump );
        registerVariable( &_vk_raytracing );
        registerVariable( &_vk_verbose );

        registerVariable( &_scr_uifont );
    }

    // Register a new cvar by a pointer to the manager member. If the name is
    // already registered keep the existing var and warn (quake semantics).
    // The value string is the source of truth, the cached float value is
    // parsed from it right away.
    auto registerVariable( CVarSct* var ) -> void {
        for ( const auto registered : _cvars ) {
            if ( registered->_name == var->_name ) {
                log::warning()( "cvar \"{}\" is already registered, keep the existing one", var->_name );

                return;
            }
        }

        var->_flags |= static_cast<uint32_t>( CVarFlags::CVAR_REGISTERED );
        var->_value = parseFloat( var->_string );

        _cvars.push_front( var );
    }

    // Creates and registers a user defined cvar, otherwise just returns it.
    // If the name is already registered the existing var is returned.
    // The reference Cmd_Exists conflict check is omitted, CVarManager has
    // no access to CmdManager.
    auto create( std::string_view varName, const char* value ) -> CVarSct* {
        for ( const auto var : _cvars ) {
            if ( var->_name == varName ) {
                return var;
            }
        }

        auto var = std::make_unique<CVarSct>();

        var->_name = varName;
        var->_string = value;
        var->_flags = static_cast<uint32_t>( CVarFlags::CVAR_USERDEFINED );

        const auto raw = var.get();

        _storage.push_front( std::move( var ) );
        registerVariable( raw );

        return raw;
    }

    auto setCallback( CVarSct* var, CVarCallbackType cb ) -> void {
        var->_callback = std::move( cb );

        if ( var->_callback ) {
            var->_flags |= static_cast<uint32_t>( CVarFlags::CVAR_CALLBACK );
        } else {
            var->_flags &= ~static_cast<uint32_t>( CVarFlags::CVAR_CALLBACK );
        }
    }

    auto setCallback( std::string_view varName, CVarCallbackType cb ) -> void {
        for ( const auto var : _cvars ) {
            if ( var->_name == varName ) {
                setCallback( var, std::move( cb ) );

                return;
            }
        }

        log::warning()( "no such cvar \"{}\", can not set callback", varName );
    }

    // Equivalent to "<name> <variable>" typed at the console
    auto set( std::string_view varName, std::string_view value ) -> void {
        const auto var = findVar( varName );

        if ( var == nullptr ) {
            log::warning()( "no such cvar \"{}\", can not set", varName );

            return;
        }

        setQuick( var, value );
    }

    // Expands value to a string and calls set
    auto setValue( std::string_view varName, const float value ) -> void {
        const auto text = formatFloatValue( value );

        set( varName, text.c_str() );
    }

    // setQuick and setValueQuick accept a cvar pointer instead of a var name,
    // but are otherwise identical to the "non-Quick" versions.
    // the cvar MUST be registered.
    auto setQuick( CVarSct* var, std::string_view value ) -> void {
        if ( ( var->_flags & ( static_cast<uint32_t>( CVarFlags::CVAR_ROM ) |
                               static_cast<uint32_t>( CVarFlags::CVAR_LOCKED ) ) ) != 0U ) {
            log::warning()( "cvar \"{}\" is read only, can not set", var->_name );

            return;
        }

        if ( ( var->_flags & static_cast<uint32_t>( CVarFlags::CVAR_REGISTERED ) ) == 0U ) {
            log::warning()( "cvar \"{}\" is not registered, can not set", var->_name );

            return;
        }

        if ( var->_string == value ) {
            return;
        }

        var->_string = value;
        var->_flags |= static_cast<uint32_t>( CVarFlags::CVAR_CHANGED );
        var->_value = parseFloat( var->_string );

        if ( var->_defaultString.empty() ) {
            // save initial value for future "reset" command
            var->_defaultString = var->_string;
        }

        // TODO: deferred, callback invocation.
    }

    auto setValueQuick( CVarSct* var, const float value ) -> void {
        const auto text = formatFloatValue( value );

        setQuick( var, text.c_str() );
    }

    auto findVar( std::string_view varName ) -> CVarSct* {
        for ( const auto var : _cvars ) {
            if ( var->_name == varName ) {
                return var;
            }
        }

        return nullptr;
    }

    auto findVarAfter( std::string_view prevVarName, uint32_t withFlags ) -> CVarSct* {
        auto it = _cvars.begin();

        if ( prevVarName[0] != '\0' ) {
            it = std::find_if( _cvars.begin(), _cvars.end(), [prevVarName]( const auto var ) -> bool {
                //
                return var->_name == prevVarName;
            } );

            if ( it == _cvars.end() ) {
                return nullptr;
            }

            ++it;
        }

        while ( it != _cvars.end() ) {
            const auto var = *it;

            if ( ( ( var->_flags & withFlags ) != 0U ) || ( withFlags == 0U ) ) {
                return var;
            }

            ++it;
        }

        return nullptr;
    }

    auto lockVar( std::string_view varName ) -> void {
        const auto var = findVar( varName );

        if ( var == nullptr ) {
            return;
        }

        var->_flags |= static_cast<uint32_t>( CVarFlags::CVAR_LOCKED );
    }

    auto unlockVar( std::string_view varName ) -> void {
        const auto var = findVar( varName );

        if ( var == nullptr ) {
            return;
        }

        var->_flags &= ~static_cast<uint32_t>( CVarFlags::CVAR_LOCKED );
    }

    auto unlockAll() -> void {
        for ( const auto var : _cvars ) {
            var->_flags &= ~static_cast<uint32_t>( CVarFlags::CVAR_LOCKED );
        }
    }

    [[nodiscard]]
    auto exists( std::string_view name ) -> bool {
        const auto it = std::find_if( _cvars.begin(), _cvars.end(), [name]( const auto var ) -> bool {
            //
            return var->_name == name;
        } );

        return it != _cvars.end();
    }

    // Print the runtime value of a named cvar (config line without arguments).
    auto describe( std::string_view name ) -> void {
        for ( const auto var : _cvars ) {
            if ( var->_name == name ) {
                log::info()( "\"{}\" is: {}", name, var->_string );

                return;
            }
        }

        log::warning()( "no such cvar \"{}\", can not describe", name );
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

    static auto formatFloatValue( float value ) -> std::string {
        auto text = std::string{};

        if ( value == static_cast<float>( static_cast<int>( value ) ) ) {
            text = std::format( "{}", static_cast<int>( value ) );
        } else {
            text = std::format( "{:.6f}", value );

            // kill trailing zeroes, never leave a trailing dot
            while ( ( text.size() > 2 ) && ( text.back() == '0' ) && ( text[text.size() - 2] != '.' ) ) {
                text.pop_back();
            }
        }

        return text;
    }

public:
    // Application wide cvars.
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

    CVarSct _sensitivity{ "sensitivity", "0.005", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };

    CVarSct _vk_debug_output{ "vk_debug_output", "0", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };
    CVarSct _vk_validation{ "vk_validation", "1", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };
    CVarSct _vk_validation_extra{ "vk_validation_extra", "0", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };
    CVarSct _vk_api_dump{ "vk_api_dump", "0", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };
    CVarSct _vk_raytracing{ "vk_raytracing", "0", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };
    CVarSct _vk_verbose{ "vk_verbose", "0", static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };

    CVarSct _scr_uifont{ "scr_uifont", "Consolas-1024-512-32-64-alpha.tga",
                         static_cast<uint32_t>( CVarFlags::CVAR_ARCHIVE ) };

private:
    // Registered cvars list, pointers to the builtins and allocated.
    std::forward_list<CVarSct*> _cvars{};
    // Storage for allocated cvars.
    std::forward_list<std::unique_ptr<CVarSct>> _storage{};
};

}  // namespace tire
