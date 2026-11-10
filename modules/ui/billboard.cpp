module;

#include <array>
#include <cstddef>

#include "image/color.h"
#include "algebra/vector2.h"
#include "algebra/vector3.h"
#include "algebra/vector4.h"

#define VERTICIES_PER_QUAD 6
#define JUST_SINGLE_QUAD 1

export module ui : billboard;

namespace tire {

using namespace algebra;

// ============================================================================
// =================== Billboard ==============================================
// ============================================================================

export struct Billboard final {
    using value_type = float;
    using vector2_type = vector2<value_type>;
    using vector3_type = vector3<value_type>;
    using vector4_type = vector4<value_type>;

    Billboard() = default;

    Billboard( const Billboard& other ) = default;

    Billboard( Billboard&& other ) = default;

    auto operator=( const Billboard& other ) -> Billboard& = default;

    auto operator=( Billboard&& other ) -> Billboard& = default;

    ~Billboard() = default;

    auto setColor( const Colorf &value ) -> void;

    auto setPos( float px, float py ) -> void;

    auto setSize( float width, float height ) -> void;

    auto setZ( float z ) -> void;

    auto draw() -> void;

    [[nodiscard]] auto lettersCount() const -> size_t;

    [[nodiscard]] auto bufferVerticesSize() const -> size_t;

    [[nodiscard]] auto bufferTexcrdsSize() const -> size_t;

    [[nodiscard]] auto bufferVertclrsSize() const -> size_t;

    [[nodiscard]] auto verteciesData() const -> const vector3<value_type> *;

    [[nodiscard]] auto texcrdsData() const -> const vector2<value_type> *;

    [[nodiscard]] auto clrsData() const -> const vector4<value_type> *;

private:
    std::array<vector3_type, JUST_SINGLE_QUAD * VERTICIES_PER_QUAD> _quadVerticies{};
    std::array<vector2_type, JUST_SINGLE_QUAD * VERTICIES_PER_QUAD> _quadTexcrds{};
    std::array<vector4_type, JUST_SINGLE_QUAD * VERTICIES_PER_QUAD> _quadsColors{};

    Colorf _color{};

    float _posX{ 0.0f };
    float _posY{ 0.0f };
    float _z{ 0.0f };

    float _width{ 1.0f };
    float _height{ 1.0f };
};

auto Billboard::setColor( const Colorf &value ) -> void {
    //
    _color = value;
}

auto Billboard::setPos( float px, float py ) -> void {
    //
    _posX = px;
    _posY = py;
}

auto Billboard::setSize( float width, float height ) -> void {
    //
    _width = width;
    _height = height;
}

auto Billboard::setZ( float z ) -> void {
    //
    _z = z;
}

auto Billboard::draw() -> void {
    const vector3_type topLeftVt = { _posX, _posY, _z };
    const vector3_type topRightVt = { _posX + _width, _posY, _z };
    const vector3_type bottomRightVt = { _posX + _width, _posY - _height, _z };
    const vector3_type bottomLeftVt = { _posX, _posY - _height, _z };

    _quadVerticies[0] = topLeftVt;
    _quadVerticies[1] = topRightVt;
    _quadVerticies[2] = bottomRightVt;
    _quadVerticies[3] = topLeftVt;
    _quadVerticies[4] = bottomRightVt;
    _quadVerticies[5] = bottomLeftVt;

    const vector2_type topLeftTc{ 0.0f, 0.0f };
    const vector2_type topRightTc{ 1.0f, 0.0f };
    const vector2_type bottomRightTc{ 1.0f, 1.0f };
    const vector2_type bottomLeftTc{ 0.0f, 1.0f };

    _quadTexcrds[0] = topLeftTc;
    _quadTexcrds[1] = topRightTc;
    _quadTexcrds[2] = bottomRightTc;
    _quadTexcrds[3] = bottomRightTc;
    _quadTexcrds[4] = bottomLeftTc;
    _quadTexcrds[5] = topLeftTc;

    const vector4_type color = _color.asVector4f();
    _quadsColors[0] = color;
    _quadsColors[1] = color;
    _quadsColors[2] = color;
    _quadsColors[3] = color;
    _quadsColors[4] = color;
    _quadsColors[5] = color;
}

auto Billboard::lettersCount() const -> size_t {
    //
    return JUST_SINGLE_QUAD;
}

auto Billboard::bufferVerticesSize() const -> size_t {
    //
    return JUST_SINGLE_QUAD * VERTICIES_PER_QUAD * sizeof( vector3_type );
}

auto Billboard::bufferTexcrdsSize() const -> size_t {
    //
    return JUST_SINGLE_QUAD * VERTICIES_PER_QUAD * sizeof( vector2_type );
}

auto Billboard::bufferVertclrsSize() const -> size_t {
    //
    return JUST_SINGLE_QUAD * VERTICIES_PER_QUAD * sizeof( vector4_type );
}

auto Billboard::verteciesData() const -> const vector3<value_type> * {
    //
    return _quadVerticies.data();
}

auto Billboard::texcrdsData() const -> const vector2<value_type> * {
    return _quadTexcrds.data();
}

auto Billboard::clrsData() const -> const vector4<value_type> * {
    return _quadsColors.data();
}

}  // namespace tire
