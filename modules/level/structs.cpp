
module;

#include <cstdint>

export module level : structs;

import algebra;

namespace tire {

using namespace algebra;

export using scalar_type = float;  // Scalar value

/* Bounding box, float values */
export struct BoundBox {
    vector3f _min{};  // minimum values of X,Y,Z
    vector3f _max{};  // maximum values of X,Y,Z
};

/* Bounding box, short values */
export struct BoundBoxShort {
    int16_t _min{};  // minimum values of X,Y,Z
    int16_t _max{};  // maximum values of X,Y,Z
};

}  // namespace tire
