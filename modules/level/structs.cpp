
module;

#include <cstdint>
#include <memory>

export module level : structs;

import algebra;
import graph;
import protocol;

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

export struct ClientEntityRecordSct {
    sproto::EntityStateSct _baseline{};
    sproto::EntityStateSct _current{};
    std::shared_ptr<Entity> _entity{};
    std::shared_ptr<MdlDrawable> _drawable{};
    uint32_t _modelIndex{};
};

}  // namespace tire
