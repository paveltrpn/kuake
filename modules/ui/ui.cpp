module;

#include <cstdint>
#include <forward_list>
#include <string>
#include <variant>

export module ui : ui;

import : label;
import : billboard;

namespace tire {

export using UiComponent = std::variant<Label, Billboard>;

// ============================================================================
// =================== Ui =====================================================
// ============================================================================

export struct Ui {
    Ui();

    Ui( const Ui &other ) = delete;

    Ui( Ui &&other ) = delete;

    auto operator=( const Ui &other ) -> Ui & = delete;

    auto operator=( Ui &&other ) -> Ui & = delete;

    virtual ~Ui() = default;

    auto label( float px, float py, const std::string &msg ) -> void;

    auto billboard( float px, float py, float sx, float sy, float z ) -> void;

    virtual auto flush( uint32_t frameId ) -> void = 0;

protected:
    std::forward_list<UiComponent> _componentsList{};
};

Ui::Ui() {
    // Preallocate.
    // _componentsList.resize( 32 );
}

auto Ui::label( float px, float py, const std::string& msg ) -> void {
    auto l = Label{};

    l.setColor( { "white" } );
    l.setGlyphGap( 0.1f );
    l.setPos( px, py );
    l.draw( msg );

    _componentsList.emplace_front( std::move( l ) );
}

auto Ui::billboard( float px, float py, float sx, float sy, float z ) -> void {
    //
    auto b = Billboard{};

    b.setPos( px, py );
    b.setSize( sx, sy );
    b.setZ( z );
    b.setColor( { "#b852ac33" } );
    b.draw();

    _componentsList.emplace_front( std::move( b ) );
}

}  // namespace tire
