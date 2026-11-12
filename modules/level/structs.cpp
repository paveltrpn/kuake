
module;

#include <cstdint>

export module level : structs;

namespace tire {

export using scalar_type = float;  // Scalar value

/* Vector or position */
export struct Vec3 {
    scalar_type _x{};  // horizontal
    scalar_type _y{};  // horizontal
    scalar_type _z{};  // vertical
};

/* Bounding box, float values */
export struct BoundBox {
    Vec3 _min{};  // minimum values of X,Y,Z
    Vec3 _max{};  // maximum values of X,Y,Z
};

/* Bounding box, short values */
export struct BoundBoxShort {
    int16_t _min{};  // minimum values of X,Y,Z
    int16_t _max{};  // maximum values of X,Y,Z
};

}  // namespace tire
