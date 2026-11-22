module;

#include <array>
#include <cstddef>

export module console : billboard;

import image;
import algebra;
import : uicomponent;

namespace tire {

using namespace algebra;

// ============================================================================
// =================== Billboard ==============================================
// ============================================================================

export struct Billboard final : UiComponentBase {
private:
    static constexpr int MAX_LETTERS_COUNT{ 64 };

public:
    Billboard() = default;

    Billboard( const Billboard& other ) = default;
    Billboard( Billboard&& other ) = default;

    auto operator=( const Billboard& other ) -> Billboard& = default;
    auto operator=( Billboard&& other ) -> Billboard& = default;

    ~Billboard() = default;

    auto setSize( float width, float height ) -> void {
        //
        _width = width;
        _height = height;
    }

    auto setZ( float z ) -> void {
        //
        _z = z;
    }

    auto draw() -> void {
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

    [[nodiscard]]
    auto lettersCount() const -> size_t override {
        //
        return MAX_LETTERS_COUNT;
    }

    [[nodiscard]]
    auto verteciesData() const -> const vector3_type* override {
        //
        return _quadVerticies.data();
    }

    [[nodiscard]]
    auto texcrdsData() const -> const vector2_type* override {
        //
        return _quadTexcrds.data();
    }

    [[nodiscard]]
    auto clrsData() const -> const vector4_type* override {
        //
        return _quadsColors.data();
    }

private:
    std::array<vector3_type, MAX_LETTERS_COUNT * VERTICIES_PER_QUAD> _quadVerticies{};
    std::array<vector2_type, MAX_LETTERS_COUNT * VERTICIES_PER_QUAD> _quadTexcrds{};
    std::array<vector4_type, MAX_LETTERS_COUNT * VERTICIES_PER_QUAD> _quadsColors{};

    float _z{ 0.0f };

    float _width{ 1.0f };
    float _height{ 1.0f };
};

}  // namespace tire
