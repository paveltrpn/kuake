module;

#include <cmath>
#include <concepts>
#include <cstddef>
#include <istream>
#include <limits>
#include <numbers>
#include <ostream>
#include <sstream>
#include <string>

export module algebra : common;

import : concepts;
import : util;

namespace tire::algebra {

export template <std::floating_point T>
constexpr T d_half_circle = T{ 180 };

/**
 * Converts degrees to radians
 */
export template <std::floating_point T>
constexpr auto degToRad( T deg ) -> T {
    return deg * ( std::numbers::pi_v<T> / d_half_circle<T> );
}

/**
 * Converts radians to degrees
 */
export template <std::floating_point T>
constexpr auto radToDeg( T rad ) -> T {
    return rad * ( d_half_circle<T> / std::numbers::pi_v<T> );
}

export template <IsVector V>
auto validBounds( const V& mins, const V& maxs ) -> bool {
    for ( size_t i{}; i < V::size; ++i ) {
        if ( !std::isfinite( mins[i] ) || !std::isfinite( maxs[i] ) ) {
            return false;
        }
    }

    for ( size_t i{}; i < V::size; ++i ) {
        if ( mins[i] > maxs[i] ) {
            return false;
        }
    }

    return true;
}

/**
 * Component-wise sum with the scalar on the left.
 */
export template <IsVector V>
auto operator+( const typename V::value_type& a, const V& v ) -> V {
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = a + v[i];
    }
    return temp;
}

/**
 * Component-wise subtraction with the scalar on the left.
 */
export template <IsVector V>
auto operator-( const typename V::value_type& a, const V& v ) -> V {
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = a - v[i];
    }
    return temp;
}

/**
 * Component-wise multiplication with the scalar on the left.
 */
export template <IsVector V>
auto operator*( const typename V::value_type& a, const V& v ) -> V {
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = a * v[i];
    }
    return temp;
}

/**
 * Component-wise division with the scalar on the left.
 */
export template <IsVector V>
auto operator/( const typename V::value_type& a, const V& v ) -> V {
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = a / v[i];
    }
    return temp;
}

/**
 * Prints the vector to a stream inside brackets components separated by a comma.
 */
export template <IsVector V>
auto operator<<( std::ostream& os, const V& v ) -> std::ostream& {
    os << '(';
    for ( size_t i = 0; i < V::size; ++i ) {
        if ( i > 0 ) {
            os << ',';
        }
        os << v[i];
    }
    os << ')';
    return os;
}

/**
 * Read a vector from a stream.
 * The vector must be inside brackets components separated by a comma.
 */
export template <IsVector V>
auto operator>>( std::istream& is, V& v ) -> std::istream& {
    char tmp{};
    is >> tmp;
    for ( size_t i = 0; i < V::size; ++i ) {
        is >> v[i];
        is >> tmp;
    }
    return is;
}

/**
 * Converts a vector to std::string.
 */
export template <IsVector V>
auto toString( const V& v ) -> std::string {
    std::stringstream ss{};
    ss << v;
    return ss.str();
}

/**
 * Dot products of vectors v1 and v2.
 */
export template <IsVector V>
auto dot( const V& v1, const V& v2 ) -> typename V::value_type {
    auto result = typename V::value_type{};
    for ( size_t i = 0; i < V::size; ++i ) {
        result += v1[i] * v2[i];
    }
    return result;
}

/**
 * Returns the geometric length of the vector.
 */
export template <IsVector V>
auto length( const V& v ) -> typename V::value_type {
    using std::sqrt;
    return sqrt( dot( v, v ) );
}

/**
 * Returns a unit length copy of the vector.
 * The vector must not have a zero length!
 */
export template <IsVector V>
auto normalize( const V& v ) -> V {
    return v / length( v );
}

/**
 * Returns the length of the vector from p1 to p2.
 */
export template <IsVector V>
auto distance( const V& p1, const V& p2 ) -> typename V::value_type {
    return length( p2 - p1 );
}

/**
 * Calculate the reflection direction for an incident vector.
 * n must be normalized.
 */
export template <IsVector V>
auto reflect( const V& v, const V& n ) -> V {
    return v - typename V::value_type{ 2 } * dot( v, n ) * n;
}

/**
 * Projects one vector on to another.
 */
export template <IsVector V>
auto project( const V& v, const V& u ) -> V {
    return dot( v, u ) / dot( u, u ) * u;
}

/**
 * Calculate the refraction direction for an incident vector.
 * @param v The incident vector.
 * @param n The normal vector.
 * @param eta Index of refraction.
 */
export template <IsVector V>
auto refract( const V& v, const V& n, const typename V::value_type& eta ) -> V {
    using std::sqrt;
    const auto d = dot( n, v );
    const auto k = typename V::value_type{ 1 } - eta * eta * ( typename V::value_type{ 1 } - d * d );
    if ( k < typename V::value_type{ 0 } ) {
        return V{};
    }
    return eta * v - ( eta * d + sqrt( k ) ) * n;
}

/**
 * Linear interpolation between v1 and v2 using a as factor.
 */
export template <IsVector V>
auto mix( const V& v1, const V& v2, const typename V::value_type& a ) -> V {
    return ( typename V::value_type{ 1 } - a ) * v1 + a * v2;
}

/**
 * Linear interpolation between v1 and v2 using a as factor.
 */
export template <IsVector V>
auto mix( const V& v1, const V& v2, const V& a ) -> V {
    auto ones = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        ones[i] = typename V::value_type{ 1 };
    }
    return ( ones - a ) * v1 + a * v2;
}

/**
 * Returns the angle (in radians) between vectors v1 and v2.
 * If v1 or v2 is zero length zero is returned.
 */
export template <IsVector V>
auto angle( const V& v1, const V& v2 ) -> typename V::value_type {
    using std::acos;
    using std::numeric_limits;
    using std::sqrt;

    const auto len = sqrt( dot( v1, v1 ) * dot( v2, v2 ) );
    if ( len <= numeric_limits<typename V::value_type>::epsilon() ) {
        return typename V::value_type{ 0 };
    }
    return acos( clamp( dot( v1, v2 ) / len, typename V::value_type{ -1 }, typename V::value_type{ 1 } ) );
}

/**
 * Linear spherical interpolation between v1 and v2 using a as factor.
 */
export template <IsVector V>
auto slerp( const V& v1, const V& v2, const typename V::value_type& a ) -> V {
    using std::sin;
    const auto theta = angle( v1, v2 );
    const auto sine = sin( theta );
    return sin( ( typename V::value_type{ 1 } - a ) * theta ) / sine * v1 + sin( a * theta ) / sine * v2;
}

/**
 * Component-wise min.
 */
export template <IsVector V>
auto min( const V& v1, const V& v2 ) -> V {
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        if ( v1[i] < v2[i] ) {
            temp[i] = v1[i];
        } else {
            temp[i] = v2[i];
        }
    }
    return temp;
}

/**
 * Component-wise min.
 */
export template <IsVector V>
auto min( const V& v, const typename V::value_type& a ) -> V {
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        if ( v[i] < a ) {
            temp[i] = v[i];
        } else {
            temp[i] = a;
        }
    }
    return temp;
}

/**
 * Component-wise max.
 */
export template <IsVector V>
auto max( const V& v1, const V& v2 ) -> V {
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        if ( v1[i] > v2[i] ) {
            temp[i] = v1[i];
        } else {
            temp[i] = v2[i];
        }
    }
    return temp;
}

/**
 * Component-wise max.
 */
export template <IsVector V>
auto max( const V& v, const typename V::value_type& a ) -> V {
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        if ( v[i] > a ) {
            temp[i] = v[i];
        } else {
            temp[i] = a;
        }
    }
    return temp;
}

/**
 * Constrain components to lie between given values.
 */
export template <IsVector V>
auto clamp( const V& v, const V& minVal, const V& maxVal ) -> V {
    return min( max( v, minVal ), maxVal );
}

/**
 * Constrain components to lie between given values.
 */
export template <IsVector V>
auto clamp( const V& v, const typename V::value_type& minVal, const typename V::value_type& maxVal ) -> V {
    return min( max( v, minVal ), maxVal );
}

/**
 * Component-wise sin.
 */
export template <IsVector V>
auto sin( const V& v ) -> V {
    using std::sin;
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = sin( v[i] );
    }
    return temp;
}

/**
 * Component-wise cos.
 */
export template <IsVector V>
auto cos( const V& v ) -> V {
    using std::cos;
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = cos( v[i] );
    }
    return temp;
}

/**
 * Component-wise tan.
 */
export template <IsVector V>
auto tan( const V& v ) -> V {
    using std::tan;
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = tan( v[i] );
    }
    return temp;
}

/**
 * Component-wise asin.
 */
export template <IsVector V>
auto asin( const V& v ) -> V {
    using std::asin;
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = asin( v[i] );
    }
    return temp;
}

/**
 * Component-wise acos.
 */
export template <IsVector V>
auto acos( const V& v ) -> V {
    using std::acos;
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = acos( v[i] );
    }
    return temp;
}

/**
 * Component-wise atan.
 */
export template <IsVector V>
auto atan( const V& v ) -> V {
    using std::atan;
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = atan( v[i] );
    }
    return temp;
}

/**
 * Component-wise sqrt.
 */
export template <IsVector V>
auto sqrt( const V& v ) -> V {
    using std::sqrt;
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = sqrt( v[i] );
    }
    return temp;
}

/**
 * Component-wise abs.
 */
export template <IsVector V>
auto abs( const V& v ) -> V {
    using std::abs;
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = abs( v[i] );
    }
    return temp;
}

/**
 * Component-wise pow.
 */
export template <IsVector V>
auto pow( const V& v1, const V& v2 ) -> V {
    using std::pow;
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = pow( v1[i], v2[i] );
    }
    return temp;
}

/**
 * Component-wise exp.
 */
export template <IsVector V>
auto exp( const V& v ) -> V {
    using std::exp;
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = exp( v[i] );
    }
    return temp;
}

/**
 * Component-wise log.
 */
export template <IsVector V>
auto log( const V& v ) -> V {
    using std::log;
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = log( v[i] );
    }
    return temp;
}

/**
 * Component-wise degToRad.
 */
export template <IsVector V>
requires std::floating_point<typename V::value_type> auto degToRad( const V& v ) -> V {
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = degToRad( v[i] );
    }
    return temp;
}

/**
 * Component-wise radToDeg.
 */
export template <IsVector V>
requires std::floating_point<typename V::value_type> auto radToDeg( const V& v ) -> V {
    auto temp = V{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = radToDeg( v[i] );
    }
    return temp;
}

/**
 * Static cast each component from the vector value type to T1.
 */
export template <typename T1, IsVector V>
requires Numerical<T1> auto staticVectorCast( const V& v ) -> typename V::template rebind<T1> {
    auto temp = typename V::template rebind<T1>{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = static_cast<T1>( v[i] );
    }
    return temp;
}

/**
 * Component-wise unpackUnorm.
 */
export template <std::floating_point TF, IsVector V>
requires UnsignedIntegral<typename V::value_type> auto unpackUnorm( const V& v ) -> typename V::template rebind<TF> {
    auto temp = typename V::template rebind<TF>{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = unpackUnorm<TF, typename V::value_type>( v[i] );
    }
    return temp;
}

/**
 * Component-wise packUnorm.
 */
export template <UnsignedIntegral TI, IsVector V>
requires std::floating_point<typename V::value_type> auto packUnorm( const V& v ) -> typename V::template rebind<TI> {
    auto temp = typename V::template rebind<TI>{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = packUnorm<TI, typename V::value_type>( v[i] );
    }
    return temp;
}

/**
 * Component-wise unpackSnorm.
 */
export template <std::floating_point TF, IsVector V>
requires SignedIntegral<typename V::value_type> auto unpackSnorm( const V& v ) -> typename V::template rebind<TF> {
    auto temp = typename V::template rebind<TF>{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = unpackSnorm<TF, typename V::value_type>( v[i] );
    }
    return temp;
}

/**
 * Component-wise packSnorm.
 */
export template <SignedIntegral TI, IsVector V>
requires std::floating_point<typename V::value_type> auto packSnorm( const V& v ) -> typename V::template rebind<TI> {
    auto temp = typename V::template rebind<TI>{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = packSnorm<TI, typename V::value_type>( v[i] );
    }
    return temp;
}

/**
 * Component-wise unpack of a plain 0..255 uint8_t vector to a float vector,
 * range is preserved, no normalization.
 */
export template <IsVector V>
requires std::same_as<typename V::value_type, uint8_t> auto unpackU8( const V& v ) ->
    typename V::template rebind<float> {
    auto temp = typename V::template rebind<float>{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = static_cast<float>( v[i] );
    }
    return temp;
}

/**
 * Component-wise pack of a float vector into a plain 0..255 uint8_t vector,
 * round-half-up and clamped into the u8 range.
 */
export template <IsVector V>
requires std::floating_point<typename V::value_type> auto packU8( const V& v ) -> typename V::template rebind<uint8_t> {
    using T = typename V::value_type;

    auto temp = typename V::template rebind<uint8_t>{};
    for ( size_t i = 0; i < V::size; ++i ) {
        temp[i] = static_cast<uint8_t>( clamp( v[i], T{ 0 }, T{ std::numeric_limits<uint8_t>::max() } ) + T{ 0.5 } );
    }
    return temp;
}

}  // namespace tire::algebra
