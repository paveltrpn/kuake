module;

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

export module console : label;

import image;
import algebra;

import : uicomponent;

namespace tire {

using namespace algebra;

// ============================================================================
// =================== GlyphStyle =============================================
// ============================================================================

export struct GlyphStyle final {
    float _width{ 0.5f };
    float _height{ 1.6f };
    float _gap{ 0.0f };
    float _scale{ 2.0f };

    Colorf _color{};
};

// Standard console text style, matches the long standing console metrics.
export const auto d_glyphStyleConsole = GlyphStyle{ 0.62f, 1.6f, -0.14f, 1.8f, Colorf{ "white" } };

// Compact style for dense info pages.
export const auto d_glyphStyleCompact = GlyphStyle{ 0.62f, 1.6f, -0.08f, 1.4f, Colorf{ "lightblue" } };

// Large headline style for page titles.
export const auto d_glyphStyleHeadline = GlyphStyle{ 0.65f, 1.6f, 0.2f, 3.0f, Colorf{ "limegreen" } };

// ============================================================================
// =================== Label ==================================================
// ============================================================================

export struct Label final : UiComponentBase {
    Label() = default;

    Label( const Label& other ) = default;
    Label( Label&& other ) = default;

    auto operator=( const Label& other ) -> Label& = default;
    auto operator=( Label&& other ) -> Label& = default;

    ~Label() = default;

    auto setGlyphWidth( float value ) -> void {
        //
        _glyphWidth = value;
        _glyphQuadWdt = _glyphWidth * _glyphScale;
    }

    auto setGlyphHeight( float value ) -> void {
        //
        _glyphHeight = value;
        _glyphQuadHgt = _glyphHeight * _glyphScale;
    }

    auto setGlyphScale( float value ) -> void {
        //
        _glyphScale = value;
        _glyphQuadWdt = _glyphWidth * _glyphScale;
        _glyphQuadHgt = _glyphHeight * _glyphScale;
    }

    auto setGlyphGap( float value ) -> void {
        //
        _glyphGap = value;
    }

    auto setGlyphStyle( const GlyphStyle& value ) -> void {
        //
        setGlyphWidth( value._width );
        setGlyphHeight( value._height );
        setGlyphGap( value._gap );
        setGlyphScale( value._scale );
        setColor( value._color );
    }

    [[nodiscard]]
    auto glyphWidth() const -> float {
        //
        return _glyphWidth;
    }

    [[nodiscard]]
    auto glyphHeight() const -> float {
        //
        return _glyphHeight;
    }

    [[nodiscard]]
    auto glyphScale() const -> float {
        //
        return _glyphScale;
    }

    [[nodiscard]]
    auto glyphGap() const -> float {
        //
        return _glyphGap;
    }

    [[nodiscard]]
    auto glyphStyle() const -> GlyphStyle {
        //
        return { _glyphWidth, _glyphHeight, _glyphGap, _glyphScale, _color };
    }

    // Returns rendered width of a string in world units for the given style,
    // matching the monospace advance and truncation used by draw.
    static auto stringWidth( const GlyphStyle& style, const std::string& text ) -> float {
        const auto length = std::min( text.size(), static_cast<size_t>( d_maxLettersCount ) );
        if ( length == 0 ) {
            return 0.0f;
        }

        const auto quadWidth = style._width * style._scale;

        return ( quadWidth + style._gap ) * static_cast<float>( length - 1 ) + quadWidth;
    }

    auto resetStringParameters() -> void {
        //
    }

    auto draw( const std::string& string ) -> void {
        // Glyph cell size in texture coordinate fractions horizontally.
        float tcGapX = 1.0f / static_cast<float>( _fontColumnCount );
        // Glyph cell size in texture coordinate fractions vertically.
        float tcGapY = 1.0f / static_cast<float>( _fontRowCount );

        // Truncation protects the fixed quad arrays from out of bounds writes.
        const auto length = std::min( string.length(), static_cast<size_t>( d_maxLettersCount ) );

        for ( size_t i{ 0 }; i < length; ++i ) {
            // Offset of the quad with the i-th glyph, depends on the quad width and the gap between quads.
            const auto offset = ( _glyphQuadWdt + _glyphGap ) * static_cast<float>( i );

            // Column in which the glyph is located.
            const auto glyphX = static_cast<float>( string[i] % _fontColumnCount );

            // Row in which the glyph is located.
            const auto glyphY = static_cast<float>( ( string[i] / _fontColumnCount ) - 1 );

            // Build character quad vertecies data.
            const vector3_type topLeftVt = { ( offset + 0.0f ) + _posX, 0.0f + _posY, _z };
            const vector3_type topRightVt = { ( offset + _glyphQuadWdt ) + _posX, 0.0f + _posY, _z };
            const vector3_type bottomRightVt = { ( offset + _glyphQuadWdt ) + _posX, -_glyphQuadHgt + _posY, _z };
            const vector3_type bottomLeftVt = { ( offset + 0.0f ) + _posX, -_glyphQuadHgt + _posY, _z };

            // Build character quad texture coordinates data.
            _letterQuadsVertecies[( i * d_verticesPerQuad ) + 0] = topLeftVt;
            _letterQuadsVertecies[( i * d_verticesPerQuad ) + 1] = topRightVt;
            _letterQuadsVertecies[( i * d_verticesPerQuad ) + 2] = bottomRightVt;
            _letterQuadsVertecies[( i * d_verticesPerQuad ) + 3] = bottomRightVt;
            _letterQuadsVertecies[( i * d_verticesPerQuad ) + 4] = bottomLeftVt;
            _letterQuadsVertecies[( i * d_verticesPerQuad ) + 5] = topLeftVt;

            const vector2_type topLeftTc{ ( tcGapX * glyphX ) + 0.0f, ( tcGapY * glyphY ) + 0.0f };
            const vector2_type topRightTc{ ( tcGapX * glyphX ) + tcGapX, ( tcGapY * glyphY ) + 0.0f };
            const vector2_type bottomRightTc{ ( tcGapX * glyphX ) + tcGapX, ( tcGapY * glyphY ) + tcGapY };
            const vector2_type bottomLeftTc{ ( tcGapX * glyphX ) + 0.0f, ( tcGapY * glyphY ) + tcGapY };

            _letterQuadsTexcrds[( i * d_verticesPerQuad ) + 0] = topLeftTc;
            _letterQuadsTexcrds[( i * d_verticesPerQuad ) + 1] = topRightTc;
            _letterQuadsTexcrds[( i * d_verticesPerQuad ) + 2] = bottomRightTc;
            _letterQuadsTexcrds[( i * d_verticesPerQuad ) + 3] = bottomRightTc;
            _letterQuadsTexcrds[( i * d_verticesPerQuad ) + 4] = bottomLeftTc;
            _letterQuadsTexcrds[( i * d_verticesPerQuad ) + 5] = topLeftTc;

            // Build character quad color data.
            const vector4_type color = _color.asVector4f();
            _letterQuadsColors[( i * d_verticesPerQuad ) + 0] = color;
            _letterQuadsColors[( i * d_verticesPerQuad ) + 1] = color;
            _letterQuadsColors[( i * d_verticesPerQuad ) + 2] = color;
            _letterQuadsColors[( i * d_verticesPerQuad ) + 3] = color;
            _letterQuadsColors[( i * d_verticesPerQuad ) + 4] = color;
            _letterQuadsColors[( i * d_verticesPerQuad ) + 5] = color;
            _lettersCount++;
        }
    }

    [[nodiscard]]
    auto lettersCount() const -> size_t override {
        //
        return _lettersCount;
    }

    [[nodiscard]]
    auto verteciesData() const -> const vector3_type* override {
        //
        return _letterQuadsVertecies.data();
    }

    [[nodiscard]]
    auto texcrdsData() const -> const vector2_type* override {
        //
        return _letterQuadsTexcrds.data();
    }

    [[nodiscard]]
    auto clrsData() const -> const vector4_type* override {
        //
        return _letterQuadsColors.data();
    }

private:
    std::array<vector3_type, d_maxLettersCount * d_verticesPerQuad> _letterQuadsVertecies{};
    std::array<vector2_type, d_maxLettersCount * d_verticesPerQuad> _letterQuadsTexcrds{};
    std::array<vector4_type, d_maxLettersCount * d_verticesPerQuad> _letterQuadsColors{};

    float _glyphWidth{ 0.5f };
    float _glyphHeight{ 1.6f };
    float _glyphGap{ 0.0f };

    float _glyphScale{ 2.0f };

    float _glyphQuadWdt{ _glyphWidth * _glyphScale };
    float _glyphQuadHgt{ _glyphHeight * _glyphScale };

    // Font format is a TGA image with the origin at the top left,
    // 32 columns by 8 rows of glyphs, the first glyph is 32 ("space").
    // The glyph cell size is obtained by dividing the image width and height
    // by the number of columns and rows respectively.
    int32_t _fontColumnCount{ 32 };  // Number of glyph columns in the font.
    int32_t _fontRowCount{ 8 };      // Number of glyph rows in the font.

    size_t _lettersCount{};
};

}  // namespace tire
