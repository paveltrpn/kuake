module;

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "image/color.h"
#include "algebra/vector2.h"
#include "algebra/vector3.h"
#include "algebra/vector4.h"

#define VERTICIES_PER_QUAD 6
#define MAX_LETTERS_COUNT 64
#define GLYPH_WIDTH 0.5f
#define GLYPH_HEIGHT 1.6f
#define GLYPH_GAP 0.0f

export module ui : label;

namespace tire {

using namespace algebra;

// ============================================================================
// =================== Label ==================================================
// ============================================================================

export struct Label final {
    using value_type = float;
    using vector2_type = vector2<value_type>;
    using vector3_type = vector3<value_type>;
    using vector4_type = vector4<value_type>;

    Label() = default;

    Label( const Label& other ) = default;

    Label( Label&& other ) = default;

    auto operator=( const Label& other ) -> Label& = default;

    auto operator=( Label&& other ) -> Label& = default;

    ~Label() = default;

    auto setGlyphWidth( float value ) -> void;

    auto setGlyphHeight( float value ) -> void;

    auto setGlyphScale( float value ) -> void;

    auto setGlyphGap( float value ) -> void;

    auto setTextPosition( float x, float y ) -> void;

    auto setColor( const Colorf &value ) -> void;

    auto resetStringParameters() -> void;

    auto setPos( float x, float y ) -> void;

    auto draw( const std::string &string ) -> void;

    [[nodiscard]] auto lettersCount() const -> size_t;

    [[nodiscard]] auto bufferVerticesSize() const -> size_t;

    [[nodiscard]] auto bufferTexcrdsSize() const -> size_t;

    [[nodiscard]] auto bufferVertclrsSize() const -> size_t;

    [[nodiscard]] auto verteciesData() const -> const vector3<value_type> *;

    [[nodiscard]] auto texcrdsData() const -> const vector2<value_type> *;

    [[nodiscard]] auto clrsData() const -> const vector4<value_type> *;

private:
    std::array<vector3_type, MAX_LETTERS_COUNT * VERTICIES_PER_QUAD> _letterQuadsVertecies{};
    std::array<vector2_type, MAX_LETTERS_COUNT * VERTICIES_PER_QUAD> _letterQuadsTexcrds{};
    std::array<vector4_type, MAX_LETTERS_COUNT * VERTICIES_PER_QUAD> _letterQuadsColors{};

    float _glyphScale{ 2.0f };

    float _glyphQuadWdt{ GLYPH_WIDTH * _glyphScale };
    float _glyphQuadHgt{ GLYPH_HEIGHT * _glyphScale };

    float _glyphGap{ GLYPH_GAP };

    float _posX{ 0.0f };
    float _posY{ 0.0f };

    // Формат шрифта - изображение TGA с началом сверху слева,
    // 32 столбца на 8 строк символов, первый символ - 32 ("пробел").
    // Размер ячейки с символом получается делением горизонтального и вертикального
    // размера изображения на количество столбцов и строк соответственно.
    int32_t _fontColumnCount{ 32 };  // Количество столбцов символов в шрифте
    int32_t _fontRowCount{ 8 };      // Количество строк символов в шрифте

    size_t _lettersCount{};

    Colorf _color{};
};

auto Label::setGlyphWidth( float value ) -> void {
    //
}

auto Label::setGlyphHeight( float value ) -> void {
    //
}

auto Label::setGlyphScale( float value ) -> void {
    //
}

auto Label::setGlyphGap( float value ) -> void {
    //
    _glyphGap = value;
}

auto Label::setTextPosition( float x, float y ) -> void {
    //
}

auto Label::setColor( const Colorf &value ) -> void {
    //
    _color = value;
}

auto Label::resetStringParameters() -> void {
    //
}

auto Label::setPos( float x, float y ) -> void {
    _posX = x;
    _posY = y;
}

auto Label::draw( const std::string &string ) -> void {
    // Размер ячейки с символом в долях текстурных координат по горизонтали
    float tcGapX = 1.0f / static_cast<float>( _fontColumnCount );
    // Размер ячейки с символом в долях текстурных координат по вертикали
    float tcGapY = 1.0f / static_cast<float>( _fontRowCount );

    for ( size_t i{ 0 }; i < string.length(); ++i ) {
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

auto Label::lettersCount() const -> size_t {
    //
    return _lettersCount;
}

auto Label::bufferVerticesSize() const -> size_t {
    //
    return _lettersCount * VERTICIES_PER_QUAD * sizeof( vector3_type );
}

auto Label::bufferTexcrdsSize() const -> size_t {
    //
    return _lettersCount * VERTICIES_PER_QUAD * sizeof( vector2_type );
}

auto Label::bufferVertclrsSize() const -> size_t {
    //
    return _lettersCount * VERTICIES_PER_QUAD * sizeof( vector4_type );
}

auto Label::verteciesData() const -> const vector3<value_type> * {
    //
    return _letterQuadsVertecies.data();
}

auto Label::texcrdsData() const -> const vector2<value_type> * {
    return _letterQuadsTexcrds.data();
}

auto Label::clrsData() const -> const vector4<value_type> * {
    return _letterQuadsColors.data();
}

}  // namespace tire
