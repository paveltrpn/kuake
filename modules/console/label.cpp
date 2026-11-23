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
export const GlyphStyle kGlyphStyleConsole = GlyphStyle{ 0.65f, 1.6f, -0.11f, 1.8f, Colorf{ "white" } };

// Compact style for dense info pages.
export const GlyphStyle kGlyphStyleCompact = GlyphStyle{ 0.65f, 1.6f, -0.08f, 1.4f, Colorf{ "lightblue" } };

// Large headline style for page titles.
export const GlyphStyle kGlyphStyleHeadline = GlyphStyle{ 0.65f, 1.6f, 0.2f, 3.0f, Colorf{ "limegreen" } };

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

    auto resetStringParameters() -> void {
        //
    }

    auto draw( const std::string& string ) -> void {
        // Размер ячейки с символом в долях текстурных координат по горизонтали
        float tcGapX = 1.0f / static_cast<float>( _fontColumnCount );
        // Размер ячейки с символом в долях текстурных координат по вертикали
        float tcGapY = 1.0f / static_cast<float>( _fontRowCount );

        // Truncation protects the fixed quad arrays from out of bounds writes.
        const auto length = std::min( string.length(), static_cast<size_t>( MAX_LETTERS_COUNT ) );

        for ( size_t i{ 0 }; i < length; ++i ) {
            // Смещение квада с i-ым символом, зависит от ширины квадов и зазора между ними
            const auto offset = ( _glyphQuadWdt + _glyphGap ) * static_cast<float>( i );

            // Столбец, в котором находится символ
            const auto glyphX = static_cast<float>( string[i] % _fontColumnCount );

            // Строка, в котором находится символ
            const auto glyphY = static_cast<float>( ( string[i] / _fontColumnCount ) - 1 );

            // Build character quad vertecies data.
            const vector3_type topLeftVt = { ( offset + 0.0f ) + _posX, 0.0f + _posY, 0.0f };
            const vector3_type topRightVt = { ( offset + _glyphQuadWdt ) + _posX, 0.0f + _posY, 0.0f };
            const vector3_type bottomRightVt = { ( offset + _glyphQuadWdt ) + _posX, -_glyphQuadHgt + _posY, 0.0f };
            const vector3_type bottomLeftVt = { ( offset + 0.0f ) + _posX, -_glyphQuadHgt + _posY, 0.0f };

            // Build character quad texture coordinates data.
            _letterQuadsVertecies[( i * VERTICIES_PER_QUAD ) + 0] = topLeftVt;
            _letterQuadsVertecies[( i * VERTICIES_PER_QUAD ) + 1] = topRightVt;
            _letterQuadsVertecies[( i * VERTICIES_PER_QUAD ) + 2] = bottomRightVt;
            _letterQuadsVertecies[( i * VERTICIES_PER_QUAD ) + 3] = bottomRightVt;
            _letterQuadsVertecies[( i * VERTICIES_PER_QUAD ) + 4] = bottomLeftVt;
            _letterQuadsVertecies[( i * VERTICIES_PER_QUAD ) + 5] = topLeftVt;

            const vector2_type topLeftTc{ ( tcGapX * glyphX ) + 0.0f, ( tcGapY * glyphY ) + 0.0f };
            const vector2_type topRightTc{ ( tcGapX * glyphX ) + tcGapX, ( tcGapY * glyphY ) + 0.0f };
            const vector2_type bottomRightTc{ ( tcGapX * glyphX ) + tcGapX, ( tcGapY * glyphY ) + tcGapY };
            const vector2_type bottomLeftTc{ ( tcGapX * glyphX ) + 0.0f, ( tcGapY * glyphY ) + tcGapY };

            _letterQuadsTexcrds[( i * VERTICIES_PER_QUAD ) + 0] = topLeftTc;
            _letterQuadsTexcrds[( i * VERTICIES_PER_QUAD ) + 1] = topRightTc;
            _letterQuadsTexcrds[( i * VERTICIES_PER_QUAD ) + 2] = bottomRightTc;
            _letterQuadsTexcrds[( i * VERTICIES_PER_QUAD ) + 3] = bottomRightTc;
            _letterQuadsTexcrds[( i * VERTICIES_PER_QUAD ) + 4] = bottomLeftTc;
            _letterQuadsTexcrds[( i * VERTICIES_PER_QUAD ) + 5] = topLeftTc;

            // Build character quad color data.
            const vector4_type color = _color.asVector4f();
            _letterQuadsColors[( i * VERTICIES_PER_QUAD ) + 0] = color;
            _letterQuadsColors[( i * VERTICIES_PER_QUAD ) + 1] = color;
            _letterQuadsColors[( i * VERTICIES_PER_QUAD ) + 2] = color;
            _letterQuadsColors[( i * VERTICIES_PER_QUAD ) + 3] = color;
            _letterQuadsColors[( i * VERTICIES_PER_QUAD ) + 4] = color;
            _letterQuadsColors[( i * VERTICIES_PER_QUAD ) + 5] = color;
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
    std::array<vector3_type, MAX_LETTERS_COUNT * VERTICIES_PER_QUAD> _letterQuadsVertecies{};
    std::array<vector2_type, MAX_LETTERS_COUNT * VERTICIES_PER_QUAD> _letterQuadsTexcrds{};
    std::array<vector4_type, MAX_LETTERS_COUNT * VERTICIES_PER_QUAD> _letterQuadsColors{};

    float _glyphWidth{ 0.5f };
    float _glyphHeight{ 1.6f };
    float _glyphGap{ 0.0f };

    float _glyphScale{ 2.0f };

    float _glyphQuadWdt{ _glyphWidth * _glyphScale };
    float _glyphQuadHgt{ _glyphHeight * _glyphScale };

    // Формат шрифта - изображение TGA с началом сверху слева,
    // 32 столбца на 8 строк символов, первый символ - 32 ("пробел").
    // Размер ячейки с символом получается делением горизонтального и вертикального
    // размера изображения на количество столбцов и строк соответственно.
    int32_t _fontColumnCount{ 32 };  // Количество столбцов символов в шрифте
    int32_t _fontRowCount{ 8 };      // Количество строк символов в шрифте

    size_t _lettersCount{};
};

}  // namespace tire
