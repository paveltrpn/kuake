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
#include <print>

export module engcontrol : cvar;

namespace tire {

enum CVarFlags : uint32_t {
    NONE = 0,
    ARCHIVE = ( 1U << 0 ),     // if set, causes it to be saved to config
    NOTIFY = ( 1U << 1 ),      // changes will be broadcasted to all players (q1)
    SERVERINFO = ( 1U << 2 ),  // added to serverinfo will be sent to clients (q1/net_dgrm.c and qwsv)
    USERINFO = ( 1U << 3 ),    // added to userinfo, will be sent to server (qwcl)
    CHANGED = ( 1U << 4 ),
    ROM = ( 1U << 6 ),
    LOCKED = ( 1U << 8 ),        // locked temporarily
    REGISTERED = ( 1U << 10 ),   // the var is added to the list of variables
    CALLBACK = ( 1U << 16 ),     // var has a callback
    USERDEFINED = ( 1U << 17 ),  // cvar was created by the user/mod, and needs to be saved a bit differently.
    AUTOCVAR = ( 1U << 18 ),     // cvar changes need to feed back to qc global changes.
};

using CVarCallbackType = std::function<void()>;

struct CVarSct {
    // Get integer parsed from the value string.
    [[nodiscard]]
    auto asInteger() const -> int {
        auto out = int{};

        const auto [ptr, ec] = std::from_chars( _string.data(), _string.data() + _string.size(), out );

        if ( ( ec != std::errc{} ) || ( ptr != _string.data() + _string.size() ) ) {
            // NOTE: warning
            std::println( "cvar \"{}\" value \"{}\" can not be converted to integer, default value used", _name,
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

        // NOTE: warning
        std::println( "cvar \"{}\" value \"{}\" can not be converted to boolean, default value used", _name,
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
    CVarManager() = default;

    // Register all known cvars by pointer, keep quake naming exactly,
    // all quake cvars must register here.
    auto init() -> void {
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
    // parsed from it right away. Entries are inserted in alphabetical order.
    auto registerVariable( CVarSct* var ) -> void {
        for ( const auto registered : _cvars ) {
            if ( registered->_name == var->_name ) {
                // NOTE: warning
                std::println( "cvar \"{}\" is already registered, keep the existing one", var->_name );

                return;
            }
        }

        // insert each entry in alphabetical order
        auto prev = _cvars.before_begin();

        for ( auto it = _cvars.begin(); it != _cvars.end(); ++it ) {
            if ( ( *it )->_name < var->_name ) {
                prev = it;
            } else {
                break;
            }
        }

        _cvars.insert_after( prev, var );

        var->_flags |= CVarFlags::REGISTERED;

        // copy the value off, because future sets will overwrite it
        const auto value = var->_string;

        var->_string.clear();

        // set it through the function to be consistent
        const auto setRom = ( var->_flags & CVarFlags::ROM ) != 0U;

        var->_flags &= ~CVarFlags::ROM;

        setQuick( var, value );

        if ( setRom ) {
            var->_flags |= CVarFlags::ROM;
        }
    }

    // Creates and registers a user defined cvar, otherwise just returns it.
    // If the name is already registered the existing var is returned.
    auto create( std::string_view varName, const char* value ) -> CVarSct* {
        const auto existing = findVar( varName );

        if ( existing != nullptr ) {
            return existing;
        }

        auto var = std::make_unique<CVarSct>();

        var->_name = varName;
        var->_string = value;
        var->_flags = CVarFlags::USERDEFINED;

        const auto raw = var.get();

        _storage.push_front( std::move( var ) );
        registerVariable( raw );

        return raw;
    }

    auto setCallback( CVarSct* var, CVarCallbackType cb ) -> void {
        var->_callback = std::move( cb );

        if ( var->_callback ) {
            var->_flags |= CVarFlags::CALLBACK;
        } else {
            var->_flags &= ~CVarFlags::CALLBACK;
        }
    }

    auto setCallback( std::string_view varName, CVarCallbackType cb ) -> void {
        for ( const auto var : _cvars ) {
            if ( var->_name == varName ) {
                setCallback( var, std::move( cb ) );

                return;
            }
        }

        // NOTE: warning
        std::println( "no such cvar \"{}\", can not set callback", varName );
    }

    // Equivalent to "<name> <variable>" typed at the console
    auto set( std::string_view varName, std::string_view value ) -> void {
        const auto var = findVar( varName );

        if ( var == nullptr ) {
            // NOTE: warning
            std::println( "no such cvar \"{}\", can not set", varName );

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
        if ( ( var->_flags & ( CVarFlags::ROM | CVarFlags::LOCKED ) ) != 0U ) {
            // NOTE: warning
            std::println( "cvar \"{}\" is read only, can not set", var->_name );

            return;
        }

        if ( ( var->_flags & CVarFlags::REGISTERED ) == 0U ) {
            // NOTE: warning
            std::println( "cvar \"{}\" is not registered, can not set", var->_name );

            return;
        }

        if ( var->_string == value ) {
            return;
        }

        var->_string = value;
        var->_flags |= CVarFlags::CHANGED;
        var->_value = parseFloat( var->_string );

        if ( var->_defaultString.empty() ) {
            // save initial value for future "reset" command
            var->_defaultString = var->_string;
        }

        if ( var->_callback ) {
            var->_callback();
        }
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

        if ( !prevVarName.empty() ) {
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

    [[nodiscard]]
    auto variableString( std::string_view varName ) -> std::string_view {
        const auto var = findVar( varName );

        if ( var == nullptr ) {
            return {};
        }

        return var->_string;
    }

    auto lockVar( std::string_view varName ) -> void {
        const auto var = findVar( varName );

        if ( var == nullptr ) {
            return;
        }

        var->_flags |= CVarFlags::LOCKED;
    }

    auto unlockVar( std::string_view varName ) -> void {
        const auto var = findVar( varName );

        if ( var == nullptr ) {
            return;
        }

        var->_flags &= ~CVarFlags::LOCKED;
    }

    auto unlockAll() -> void {
        for ( const auto var : _cvars ) {
            var->_flags &= ~CVarFlags::LOCKED;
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
    CVarSct _application_name{ "_application_name", "kuake", CVarFlags::ARCHIVE };
    CVarSct _engine_name{ "_engine_name", "kuake", CVarFlags::ARCHIVE };

    CVarSct _vid_fullscreen{ "vid_fullscreen", "0", CVarFlags::ARCHIVE };
    CVarSct _vid_resizeable{ "vid_resizeable", "0", CVarFlags::ARCHIVE };
    CVarSct _vid_config_x{ "vid_config_x", "1200", CVarFlags::ARCHIVE };
    CVarSct _vid_config_y{ "vid_config_y", "800", CVarFlags::ARCHIVE };
    CVarSct _vid_window_x{ "vid_window_x", "300", CVarFlags::ARCHIVE };
    CVarSct _vid_window_y{ "vid_window_y", "300", CVarFlags::ARCHIVE };
    CVarSct _vid_background_color{ "vid_background_color", "#0c0c1c", CVarFlags::ARCHIVE };
    CVarSct _vid_doublebuffer{ "vid_doublebuffer", "1", CVarFlags::ARCHIVE };
    CVarSct _vid_frame_count{ "vid_frame_count", "3", CVarFlags::ARCHIVE };
    CVarSct _vid_vsync{ "vid_vsync", "1", CVarFlags::ARCHIVE };

    CVarSct _sensitivity{ "sensitivity", "0.005", CVarFlags::ARCHIVE };

    CVarSct _vk_debug_output{ "vk_debug_output", "0", CVarFlags::ARCHIVE };
    CVarSct _vk_validation{ "vk_validation", "1", CVarFlags::ARCHIVE };
    CVarSct _vk_validation_extra{ "vk_validation_extra", "0", CVarFlags::ARCHIVE };
    CVarSct _vk_api_dump{ "vk_api_dump", "0", CVarFlags::ARCHIVE };
    CVarSct _vk_raytracing{ "vk_raytracing", "0", CVarFlags::ARCHIVE };
    CVarSct _vk_verbose{ "vk_verbose", "0", CVarFlags::ARCHIVE };

    CVarSct _scr_uifont{ "scr_uifont", "Consolas-1024-512-32-64-alpha.tga", CVarFlags::ARCHIVE };

private:
    // Registered cvars list, pointers to the builtins and allocated.
    std::forward_list<CVarSct*> _cvars{};
    // Storage for allocated cvars.
    std::forward_list<std::unique_ptr<CVarSct>> _storage{};
};

}  // namespace tire
