module;

#include <cstdint>
#include <cstdlib>

export module common : quaketypes;

import algebra;

namespace tire {

using namespace algebra;

export using byte = uint8_t;
export using qboolean = int32_t;

export using func_t = int;
export using string_t = int;

export using vec_t = float;

export struct vec3_t {
    auto operator[]( size_t index ) const -> vec_t {
        //
        return _data[index];
    }

    auto operator=( vector3f b ) -> vec3_t& {
        _data[0] = b.x();
        _data[1] = b.y();
        _data[2] = b.z();

        return *this;
    };

    auto operator=( vector3d b ) -> vec3_t& {
        _data[0] = static_cast<float>( b.x() );
        _data[1] = static_cast<float>( b.y() );
        _data[2] = static_cast<float>( b.z() );

        return *this;
    };

    [[nodiscard]]
    auto data() const -> const vec_t* {
        return _data;
    }

    vec_t _data[3];
};

export struct vrect_s {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
};

export using vrect_t = vrect_s;

export struct link_s {
    struct link_s *prev, *next;
};

export using link_t = link_s;

export auto ClearLink( link_t* l ) -> void {
    l->prev = l->next = l;
}

export auto RemoveLink( link_t* l ) -> void {
    l->next->prev = l->prev;
    l->prev->next = l->next;
}

export auto InsertLinkBefore( link_t* l, link_t* before ) -> void {
    l->next = before;
    l->prev = before->prev;
    l->prev->next = l;
    l->next->prev = l;
}

export auto InsertLinkAfter( link_t* l, link_t* after ) -> void {
    l->next = after->next;
    l->prev = after;
    l->prev->next = l;
    l->next->prev = l;
}

// TODO: Better place for this?
struct areanode_s {
    int axis;
    float dist;
    struct areanode_s* children[2];

    link_t trigger_edicts;
    link_t solid_edicts;
};

using areanode_t = areanode_s;

}  // namespace tire
