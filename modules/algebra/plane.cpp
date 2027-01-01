module;

#include <cmath>
#include <concepts>

export module algebra : plane;

import : vector3;

namespace tire::algebra {

// ============================================================================
// ======================== plane =============================================
// ============================================================================

export template <typename T>
requires std::floating_point<T> struct plane final {
    using value_type = T;
    using self = plane<value_type>;

    plane() = default;

    plane( const vector3<value_type>& normal, value_type dist )
        : _normal{ normal }, _dist{ dist } {}

    plane( const self& rhs ) = default;

    plane( self&& rhs ) = default;

    auto operator=( const self& rhs ) -> self& = default;

    auto operator=( self&& rhs ) -> self& = default;

    ~plane() = default;

    auto normal() const -> vector3<value_type> {
        return _normal;
    }

    auto dist() const -> value_type {
        return _dist;
    }

    [[nodiscard]]
    auto isFinite() const -> bool {
        return _normal.isFinite() && std::isfinite( _dist );
    }

    auto signedDistance( const vector3<value_type>& point ) const -> value_type {
        return _normal.dot( point ) - _dist;
    }

    auto project( const vector3<value_type>& point ) const -> vector3<value_type> {
        const value_type sqLength = _normal.sqLength();

        if ( sqLength > 0.0 ) {
            return point - _normal * ( signedDistance( point ) / sqLength );
        }

        return point;
    }

    auto normalizeSelf() -> void {
        const value_type len = _normal.length();

        if ( len > 0.0 ) {
            _normal /= len;
            _dist /= len;
        }
    }

    auto inverse() const -> self {
        return { -_normal, -_dist };
    }

    friend auto operator==( const self& lhs, const self& rhs ) -> bool {
        return ( lhs._normal == rhs._normal ) && ( lhs._dist == rhs._dist );
    }

    friend auto operator!=( const self& lhs, const self& rhs ) -> bool {
        return !( lhs == rhs );
    }

private:
    vector3<value_type> _normal{};
    value_type _dist{};
};

export using planef = plane<float>;
export using planed = plane<double>;

}
