module;

#include <cstddef>

export module console : uicomponent;

import image;
import algebra;

namespace tire {

using namespace algebra;

// ============================================================================
// =================== UiComponentBase ========================================
// ============================================================================

export struct UiComponentBase {
protected:
    static constexpr int VERTICIES_PER_QUAD{ 6 };
    static constexpr int MAX_LETTERS_COUNT{ 64 };

public:
    using value_type = float;
    using vector2_type = vector2<value_type>;
    using vector3_type = vector3<value_type>;
    using vector4_type = vector4<value_type>;

    UiComponentBase() = default;

    UiComponentBase( const UiComponentBase& other ) = default;
    UiComponentBase( UiComponentBase&& other ) = default;

    auto operator=( const UiComponentBase& other ) -> UiComponentBase& = default;
    auto operator=( UiComponentBase&& other ) -> UiComponentBase& = default;

    virtual ~UiComponentBase() = default;

    [[nodiscard]]
    virtual auto lettersCount() const -> size_t = 0;

    [[nodiscard]]
    virtual auto verteciesData() const -> const vector3_type* = 0;

    [[nodiscard]]
    virtual auto texcrdsData() const -> const vector2_type* = 0;

    [[nodiscard]]
    virtual auto clrsData() const -> const vector4_type* = 0;

    auto setColor( const Colorf& value ) -> void {
        //
        _color = value;
    }

    auto setPos( float x, float y ) -> void {
        //
        _posX = x;
        _posY = y;
    }

    auto setZ( float z ) -> void {
        //
        _z = z;
    }

    [[nodiscard]]
    auto z() const -> float {
        //
        return _z;
    }

    [[nodiscard]]
    auto bufferVerticesSize() const -> size_t {
        //
        return lettersCount() * VERTICIES_PER_QUAD * sizeof( vector3_type );
    }

    [[nodiscard]]
    auto bufferTexcrdsSize() const -> size_t {
        //
        return lettersCount() * VERTICIES_PER_QUAD * sizeof( vector2_type );
    }

    [[nodiscard]]
    auto bufferVertclrsSize() const -> size_t {
        //
        return lettersCount() * VERTICIES_PER_QUAD * sizeof( vector4_type );
    }

protected:
    float _posX{ 0.0f };
    float _posY{ 0.0f };
    float _z{ 0.0f };

    Colorf _color{};
};

}  // namespace tire
