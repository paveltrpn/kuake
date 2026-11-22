module;

#include <cstdint>
#include <forward_list>
#include <string>
#include <variant>

export module console : console;

import algebra;

import : consoledata;
import : label;
import : billboard;

namespace tire {

export using UiComponent = std::variant<Label, Billboard>;

// ============================================================================
// =================== Console ================================================
// ============================================================================

export struct Console : ConsoleData {
    Console() {
        // Preallocate.
        // _componentsList.resize( 32 );
    }

    Console( const Console& other ) = delete;

    Console( Console&& other ) = delete;

    auto operator=( const Console& other ) -> Console& = delete;

    auto operator=( Console&& other ) -> Console& = delete;

    virtual ~Console() = default;

    auto label( float px, float py, const std::string& msg ) -> void {
        auto l = Label{};

        l.setColor( { "white" } );
        l.setGlyphGap( 0.1f );
        l.setPos( px, py );
        l.draw( msg );

        _componentsList.emplace_front( std::move( l ) );
    }

    auto billboard( float px, float py, float sx, float sy, float z ) -> void {
        //
        auto b = Billboard{};

        b.setPos( px, py );
        b.setSize( sx, sy );
        b.setZ( z );
        b.setColor( { "#b852ac33" } );
        b.draw();

        _componentsList.emplace_front( std::move( b ) );
    }

    auto frameData( float frameDuration ) -> void override {
        //
        _frameDuration = frameDuration;
    }

    auto cameraPosData( algebra::vector3f pos ) -> void override {
        //
        _cameraPos = pos;
    }

    auto cameraAnglesData( float azimuth, float elevation ) -> void override {
        //
        _cameraAngles = algebra::vector2f{ azimuth, elevation };
    }

    auto eyeVectorData( algebra::vector3f eye ) -> void override {
        //
        _eyeVector = eye;
    }

    virtual auto flush( uint32_t frameId ) -> void = 0;

protected:
    std::forward_list<UiComponent> _componentsList{};
};

}  // namespace tire
