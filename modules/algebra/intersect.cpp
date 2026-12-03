// Portions of this code belongs to GML linear algebra library by Markus Ilmola.
// Distributed under the Boost Software License, Version 1.0.

module;

#include <cmath>
#include <limits>
#include <tuple>

export module algebra : intersect;

import : concepts;
import : common;
import : vector2;
import : vector3;

namespace tire::algebra {

/**
 * Computes the intersection of a ray and a plane.
 * A plane in 3D, a line in 2D.
 * @param origin Origin of the ray
 * @param direction Unit length direction of the ray.
 * @param center Any point on the plane
 * @param normal Unit length normal vector of the plane
 * @return Returns a tuple consisting of a bool denoting whether there was an
 * intersection (true) or not (false, when the ray is parallel to the plane)
 * and a scalar denoting the distance to the intersection point (positive or
 * negative depending if the point is in front of or behind the origin).
 */
export template <typename V>
requires Numerical<typename V::value_type> auto intersectRayPlane( const V& origin, const V& direction, const V& center,
                                                                   const V& normal )
    -> std::tuple<bool, typename V::value_type> {
    using T = typename V::value_type;
    using std::abs;

    const T divisor = dot( direction, normal );

    if ( abs( divisor ) < std::numeric_limits<T>::epsilon() ) {
        return std::make_tuple( false, static_cast<T>( 0 ) );
    }

    const T d = dot( center, normal );

    return std::make_tuple( true, ( d - dot( origin, normal ) ) / divisor );
}

/**
 * Computes the intersection of a ray and a sphere.
 * A sphere in 3D, a circle in 2D.
 * @param origin Origin of the ray
 * @param direction Unit length direction of the ray.
 * @param center Position of the center of the sphere.
 * @param radius Radius of the sphere.
 * @return Returns a tuple consisting of a bool denoting whether there was an
 * intersection (true) or not (false) and two scalars denoting the distances to
 * the front and back intersection points (positive or negative depending if
 * the point is in front of or behind the origin).
 */
export template <typename V>
requires Numerical<typename V::value_type> auto intersectRaySphere( const V& origin, const V& direction, const V& center,
                                                                    typename V::value_type radius )
    -> std::tuple<bool, typename V::value_type, typename V::value_type> {
    using T = typename V::value_type;
    using std::sqrt;

    const V L = center - origin;
    const T tca = dot( L, direction );
    const T d2 = dot( L, L ) - tca * tca;

    const T radius2 = radius * radius;
    if ( d2 > radius2 ) {
        return std::make_tuple( false, static_cast<T>( 0 ), static_cast<T>( 0 ) );
    }

    const T thc = sqrt( radius2 - d2 );

    return std::make_tuple( true, tca - thc, tca + thc );
}

}  // namespace tire::algebra
