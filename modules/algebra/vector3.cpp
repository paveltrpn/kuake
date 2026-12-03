module;

#include <array>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <istream>
#include <limits>
#include <ostream>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>

export module algebra : vector3;

import : concepts;
import : common;
import : util;

namespace tire::algebra {

// ============================================================================
// ======================= vector3 ============================================
// ============================================================================

export template <typename T>
requires Numerical<T> struct vector3 final {
    using value_type = T;
    using self = vector3<value_type>;

    vector3() = default;

    vector3( value_type x, value_type y, value_type z )
        : _data{ x, y, z } {
        //
    }

    vector3( const std::array<value_type, 3>& arr )
        : _data{ arr[0], arr[1], arr[2] } {
        //
    }

    vector3( const self& rhs ) = default;

    vector3( self&& rhs ) = default;

    auto operator=( const self& rhs ) -> self& = default;

    auto operator=( self&& rhs ) -> self& = default;

    ~vector3() = default;

    auto x() const -> value_type {
        //
        return _data[0];
    }

    auto y() const -> value_type {
        //
        return _data[1];
    }

    auto z() const -> value_type {
        //
        return _data[2];
    }

    auto plus( const self& b ) -> void {
        _data[0] += b._data[0];
        _data[1] += b._data[1];
        _data[2] += b._data[2];
    }

    auto minus( const self& b ) -> void {
        _data[0] -= b._data[0];
        _data[1] -= b._data[1];
        _data[2] -= b._data[2];
    }

    auto inverse() const -> self {
        //
        return { -_data[0], -_data[1], -_data[2] };
    }

    template <typename U>
    auto scaleSelf( U factor ) -> void {
        _data[0] *= factor;
        _data[1] *= factor;
        _data[2] *= factor;
    }

    template <typename U>
    auto scale( U factor ) -> self {
        const auto x = _data[0] * factor;
        const auto y = _data[1] * factor;
        const auto z = _data[2] * factor;
        return { value_type( x ), value_type( y ), value_type( z ) };
    }

    auto dot( const self& b ) const -> value_type {
        return _data[0] * b._data[0] + _data[1] * b._data[1] + _data[2] * b._data[2];
    }

    auto sqLength() const -> value_type {
        //
        return dot( *this );
    }

    auto length() const -> value_type {
        // TODO: call proper square root function for float and double
        using std::sqrt;
        return sqrt( sqLength() );
    }

    auto normalizeSelf() -> void {
        const value_type len = length();

        if ( len > 0.0 ) {
            *this = *this / len;
        }
    }

    auto cross( const self& other ) const -> self {
        return { _data[1] * other._data[2] - _data[2] * other._data[1],
                 _data[2] * other._data[0] - _data[0] * other._data[2],
                 _data[0] * other._data[1] - _data[1] * other._data[0] };
    }

    auto operator[]( size_t index ) -> value_type& {
        //
        return _data[index];
    }

    auto operator[]( size_t index ) const -> const value_type& {
        //
        return _data[index];
    }

    friend auto operator+( const self& lhs, const self& rhs ) -> self {
        auto rt = lhs;
        rt.plus( rhs );
        return rt;
    }

    friend auto operator+( const self& lhs, const value_type& s ) -> self {
        auto rt = lhs;
        rt += s;
        return rt;
    }

    auto operator+=( const self& rhs ) -> self& {
        ( *this ).plus( rhs );
        return *this;
    }

    auto operator+=( const value_type& s ) -> self& {
        _data[0] += s;
        _data[1] += s;
        _data[2] += s;
        return *this;
    }

    friend auto operator-( const self& lhs, const self& rhs ) -> self {
        auto rt = lhs;
        rt.minus( rhs );
        return rt;
    }

    friend auto operator-( const self& lhs, const value_type& s ) -> self {
        auto rt = lhs;
        rt -= s;
        return rt;
    }

    auto operator-=( const self& rhs ) -> self& {
        ( *this ).minus( rhs );
        return *this;
    }

    auto operator-=( const value_type& s ) -> self& {
        _data[0] -= s;
        _data[1] -= s;
        _data[2] -= s;
        return *this;
    }

    friend auto operator*( const self& lhs, const self& rhs ) -> self {
        auto rt = lhs;
        rt *= rhs;
        return rt;
    }

    friend auto operator*( const self& lhs, const value_type& s ) -> self {
        auto rt = lhs;
        rt *= s;
        return rt;
    }

    auto operator*=( const self& rhs ) -> self& {
        _data[0] *= rhs._data[0];
        _data[1] *= rhs._data[1];
        _data[2] *= rhs._data[2];

        return *this;
    }

    auto operator*=( const value_type& s ) -> self& {
        _data[0] *= s;
        _data[1] *= s;
        _data[2] *= s;

        return *this;
    }

    friend auto operator/( const self& lhs, const self& rhs ) -> self {
        auto rt = lhs;
        rt /= rhs;

        return rt;
    }

    friend auto operator/( const self& lhs, const value_type& s ) -> self {
        auto rt = lhs;
        rt /= s;

        return rt;
    }

    auto operator/=( const self& rhs ) -> self& {
        _data[0] /= rhs._data[0];
        _data[1] /= rhs._data[1];
        _data[2] /= rhs._data[2];

        return *this;
    }

    auto operator/=( const value_type& s ) -> self& {
        _data[0] /= s;
        _data[1] /= s;
        _data[2] /= s;

        return *this;
    }

    friend auto operator-( const self& v ) -> self {
        //
        return self{ -v._data[0], -v._data[1], -v._data[2] };
    }

    friend auto operator==( const self& lhs, const self& rhs ) -> bool {
        if ( lhs._data[0] != rhs._data[0] ) {
            return false;
        }

        if ( lhs._data[1] != rhs._data[1] ) {
            return false;
        }

        if ( lhs._data[2] != rhs._data[2] ) {
            return false;
        }

        return true;
    }

    friend auto operator!=( const self& lhs, const self& rhs ) -> bool {
        if ( lhs._data[0] != rhs._data[0] ) {
            return true;
        }
        if ( lhs._data[1] != rhs._data[1] ) {
            return true;
        }
        if ( lhs._data[2] != rhs._data[2] ) {
            return true;
        }
        return false;
    }

    auto data() -> value_type* {
        //
        return &_data[0];
    }

    auto data() const -> const value_type* {
        //
        return &_data[0];
    }

    template <size_t I>
    auto get() & -> value_type& {
        return _data[I];
    }

    template <size_t I>
    auto get() const& -> const value_type& {
        return _data[I];
    }

    template <size_t I>
    auto get() && -> value_type&& {
        return std::move( _data[I] );
    }

private:
    std::array<value_type, 3> _data{};
};

export using vector3f = vector3<float>;
export using vector3d = vector3<double>;

// Free functions.

/**
 * Component-wise sum with the scalar on the left.
 */
export template <typename T>
requires Numerical<T> auto operator+( const T& a, const vector3<T>& v ) -> vector3<T> {
    return vector3<T>{ a + v[0], a + v[1], a + v[2] };
}

/**
 * Component-wise subtraction with the scalar on the left.
 */
export template <typename T>
requires Numerical<T> auto operator-( const T& a, const vector3<T>& v ) -> vector3<T> {
    return vector3<T>{ a - v[0], a - v[1], a - v[2] };
}

/**
 * Component-wise multiplication with the scalar on the left.
 */
export template <typename T>
requires Numerical<T> auto operator*( const T& a, const vector3<T>& v ) -> vector3<T> {
    return vector3<T>{ a * v[0], a * v[1], a * v[2] };
}

/**
 * Component-wise division with the scalar on the left.
 */
export template <typename T>
requires Numerical<T> auto operator/( const T& a, const vector3<T>& v ) -> vector3<T> {
    return vector3<T>{ a / v[0], a / v[1], a / v[2] };
}

/**
 * Prints the vector to a stream inside brackets components separated by a comma.
 */
export template <typename T>
requires Numerical<T> auto operator<<( std::ostream& os, const vector3<T>& v ) -> std::ostream& {
    os << '(' << v[0] << ',' << v[1] << ',' << v[2] << ')';
    return os;
}

/**
 * Read a vector from a stream.
 * The vector must be inside brackets components separated by a comma.
 */
export template <typename T>
requires Numerical<T> auto operator>>( std::istream& is, vector3<T>& v ) -> std::istream& {
    char tmp{};
    is >> tmp;
    is >> v[0];
    is >> tmp;
    is >> v[1];
    is >> tmp;
    is >> v[2];
    is >> tmp;
    return is;
}

/**
 * Converts a vector to std::string.
 */
export template <typename T>
requires Numerical<T> auto toString( const vector3<T>& v ) -> std::string {
    std::stringstream ss{};
    ss << v;
    return ss.str();
}

/**
 * Dot products of vectors v1 and v2.
 */
export template <typename T>
requires Numerical<T> auto dot( const vector3<T>& v1, const vector3<T>& v2 ) -> T {
    return v1[0] * v2[0] + v1[1] * v2[1] + v1[2] * v2[2];
}

/**
 * Cross product of two 3 component vectors.
 */
export template <typename T>
requires Numerical<T> auto cross( const vector3<T>& v1, const vector3<T>& v2 ) -> vector3<T> {
    return vector3<T>{ v1[1] * v2[2] - v1[2] * v2[1], v1[2] * v2[0] - v1[0] * v2[2], v1[0] * v2[1] - v1[1] * v2[0] };
}

/**
 * Returns the geometric length of the vector.
 */
export template <typename T>
requires Numerical<T> auto length( const vector3<T>& v ) -> T {
    using std::sqrt;
    return sqrt( dot( v, v ) );
}

/**
 * Returns a unit length copy of the vector.
 * The vector must not have a zero length!
 */
export template <typename T>
requires Numerical<T> auto normalize( const vector3<T>& v ) -> vector3<T> {
    return v / length( v );
}

/**
 * Returns the length of the vector from p1 to p2.
 */
export template <typename T>
requires Numerical<T> auto distance( const vector3<T>& p1, const vector3<T>& p2 ) -> T {
    return length( p2 - p1 );
}

/**
 * Computes the area between the 3 points.
 */
export template <typename T>
requires Numerical<T> auto area( const vector3<T>& p1, const vector3<T>& p2, const vector3<T>& p3 ) -> T {
    return length( cross( p2 - p1, p3 - p1 ) ) / T{ 2 };
}

/**
 * Calculate the reflection direction for an incident vector.
 * n must be normalized.
 */
export template <typename T>
requires Numerical<T> auto reflect( const vector3<T>& v, const vector3<T>& n ) -> vector3<T> {
    return v - T{ 2 } * dot( v, n ) * n;
}

/**
 * Projects one vector on to another.
 */
export template <typename T>
requires Numerical<T> auto project( const vector3<T>& v, const vector3<T>& u ) -> vector3<T> {
    return dot( v, u ) / dot( u, u ) * u;
}

/**
 * Calculate the refraction direction for an incident vector.
 * @param v The incident vector.
 * @param n The normal vector.
 * @param eta Index of refraction.
 */
export template <typename T>
requires Numerical<T> auto refract( const vector3<T>& v, const vector3<T>& n, const T& eta ) -> vector3<T> {
    using std::sqrt;
    T d = dot( n, v );
    T k = T{ 1 } - eta * eta * ( T{ 1 } - d * d );
    if ( k < T{ 0 } ) {
        return vector3<T>{};
    }
    return eta * v - ( eta * d + sqrt( k ) ) * n;
}

/**
 * Linear interpolation between v1 and v2 using a as factor.
 */
export template <typename T>
requires Numerical<T> auto mix( const vector3<T>& v1, const vector3<T>& v2, const T& a ) -> vector3<T> {
    return ( T{ 1 } - a ) * v1 + a * v2;
}

/**
 * Linear interpolation between v1 and v2 using a as factor.
 */
export template <typename T>
requires Numerical<T> auto mix( const vector3<T>& v1, const vector3<T>& v2, const vector3<T>& a ) -> vector3<T> {
    return ( vector3<T>{ T{ 1 }, T{ 1 }, T{ 1 } } - a ) * v1 + a * v2;
}

/**
 * Returns the angle (in radians) between vectors v1 and v2.
 * If v1 or v2 is zero length zero is returned.
 */
export template <typename T>
requires Numerical<T> auto angle( const vector3<T>& v1, const vector3<T>& v2 ) -> T {
    using std::acos;
    using std::numeric_limits;
    using std::sqrt;

    const T len = sqrt( dot( v1, v1 ) * dot( v2, v2 ) );
    if ( len <= numeric_limits<T>::epsilon() ) {
        return T{ 0 };
    }
    return acos( clamp( dot( v1, v2 ) / len, T{ -1 }, T{ 1 } ) );
}

/**
 * Linear spherical interpolation between v1 and v2 using a as factor.
 */
export template <typename T>
requires Numerical<T> auto slerp( const vector3<T>& v1, const vector3<T>& v2, const T& a ) -> vector3<T> {
    using std::sin;
    const T theta = angle( v1, v2 );
    const T sine = sin( theta );
    return sin( ( T{ 1 } - a ) * theta ) / sine * v1 + sin( a * theta ) / sine * v2;
}

/**
 * Component-wise min.
 */
export template <typename T>
requires Numerical<T> auto min( const vector3<T>& v1, const vector3<T>& v2 ) -> vector3<T> {
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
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
export template <typename T>
requires Numerical<T> auto min( const vector3<T>& v, const T& a ) -> vector3<T> {
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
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
export template <typename T>
requires Numerical<T> auto max( const vector3<T>& v1, const vector3<T>& v2 ) -> vector3<T> {
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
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
export template <typename T>
requires Numerical<T> auto max( const vector3<T>& v, const T& a ) -> vector3<T> {
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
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
export template <typename T>
requires Numerical<T> auto clamp( const vector3<T>& v, const vector3<T>& minVal, const vector3<T>& maxVal )
    -> vector3<T> {
    return min( max( v, minVal ), maxVal );
}

/**
 * Constrain components to lie between given values.
 */
export template <typename T>
requires Numerical<T> auto clamp( const vector3<T>& v, const T& minVal, const T& maxVal ) -> vector3<T> {
    return min( max( v, minVal ), maxVal );
}

/**
 * Computes the unit length normal of a triangle with vertices p1, p2 and p3.
 * The points must not lie on the same line!
 */
export template <typename T>
requires Numerical<T> auto normal( const vector3<T>& p1, const vector3<T>& p2, const vector3<T>& p3 ) -> vector3<T> {
    return normalize( cross( p2 - p1, p3 - p1 ) );
}

/**
 * Component-wise sin.
 */
export template <typename T>
requires Numerical<T> auto sin( const vector3<T>& v ) -> vector3<T> {
    using std::sin;
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = sin( v[i] );
    }
    return temp;
}

/**
 * Component-wise cos.
 */
export template <typename T>
requires Numerical<T> auto cos( const vector3<T>& v ) -> vector3<T> {
    using std::cos;
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = cos( v[i] );
    }
    return temp;
}

/**
 * Component-wise tan.
 */
export template <typename T>
requires Numerical<T> auto tan( const vector3<T>& v ) -> vector3<T> {
    using std::tan;
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = tan( v[i] );
    }
    return temp;
}

/**
 * Component-wise asin.
 */
export template <typename T>
requires Numerical<T> auto asin( const vector3<T>& v ) -> vector3<T> {
    using std::asin;
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = asin( v[i] );
    }
    return temp;
}

/**
 * Component-wise acos.
 */
export template <typename T>
requires Numerical<T> auto acos( const vector3<T>& v ) -> vector3<T> {
    using std::acos;
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = acos( v[i] );
    }
    return temp;
}

/**
 * Component-wise atan.
 */
export template <typename T>
requires Numerical<T> auto atan( const vector3<T>& v ) -> vector3<T> {
    using std::atan;
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = atan( v[i] );
    }
    return temp;
}

/**
 * Component-wise sqrt.
 */
export template <typename T>
requires Numerical<T> auto sqrt( const vector3<T>& v ) -> vector3<T> {
    using std::sqrt;
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = sqrt( v[i] );
    }
    return temp;
}

/**
 * Component-wise abs.
 */
export template <typename T>
requires Numerical<T> auto abs( const vector3<T>& v ) -> vector3<T> {
    using std::abs;
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = abs( v[i] );
    }
    return temp;
}

/**
 * Component-wise pow.
 */
export template <typename T>
requires Numerical<T> auto pow( const vector3<T>& v1, const vector3<T>& v2 ) -> vector3<T> {
    using std::pow;
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = pow( v1[i], v2[i] );
    }
    return temp;
}

/**
 * Component-wise exp.
 */
export template <typename T>
requires Numerical<T> auto exp( const vector3<T>& v ) -> vector3<T> {
    using std::exp;
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = exp( v[i] );
    }
    return temp;
}

/**
 * Component-wise log.
 */
export template <typename T>
requires Numerical<T> auto log( const vector3<T>& v ) -> vector3<T> {
    using std::log;
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = log( v[i] );
    }
    return temp;
}

/**
 * Component-wise degToRad.
 */
export template <std::floating_point T>
auto degToRad( const vector3<T>& v ) -> vector3<T> {
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = degToRad( v[i] );
    }
    return temp;
}

/**
 * Component-wise radToDeg.
 */
export template <std::floating_point T>
auto radToDeg( const vector3<T>& v ) -> vector3<T> {
    auto temp = vector3<T>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = radToDeg( v[i] );
    }
    return temp;
}

/**
 * Static cast each component from T2 to T1.
 */
export template <typename T1, typename T2>
requires Numerical<T1>&& Numerical<T2> auto staticVectorCast( const vector3<T2>& v ) -> vector3<T1> {
    auto temp = vector3<T1>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = static_cast<T1>( v[i] );
    }
    return temp;
}

/**
 * Component-wise unpackUnorm.
 */
export template <std::floating_point TF, UnsignedIntegral TI>
auto unpackUnorm( const vector3<TI>& v ) -> vector3<TF> {
    auto temp = vector3<TF>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = unpackUnorm<TF, TI>( v[i] );
    }
    return temp;
}

/**
 * Component-wise packUnorm.
 */
export template <UnsignedIntegral TI, std::floating_point TF>
auto packUnorm( const vector3<TF>& v ) -> vector3<TI> {
    auto temp = vector3<TI>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = packUnorm<TI, TF>( v[i] );
    }
    return temp;
}

/**
 * Component-wise unpackSnorm.
 */
export template <std::floating_point TF, SignedIntegral TI>
auto unpackSnorm( const vector3<TI>& v ) -> vector3<TF> {
    auto temp = vector3<TF>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = unpackSnorm<TF, TI>( v[i] );
    }
    return temp;
}

/**
 * Component-wise packSnorm.
 */
export template <SignedIntegral TI, std::floating_point TF>
auto packSnorm( const vector3<TF>& v ) -> vector3<TI> {
    auto temp = vector3<TI>{};
    for ( size_t i = 0; i < 3; ++i ) {
        temp[i] = packSnorm<TI, TF>( v[i] );
    }
    return temp;
}

/**
 * Pack a linear srgb color value to (non-linear) fixed-point.
 */
export template <typename TI, typename TF>
requires UnsignedIntegral<TI>&& std::floating_point<TF> auto packSrgb( const vector3<TF>& v ) -> vector3<TI> {
    const auto delinearize = []( TF cl ) -> TF {
        using std::pow;
        if ( cl <= static_cast<TF>( 0 ) ) {
            return static_cast<TF>( 0 );
        }
        if ( cl >= static_cast<TF>( 1 ) ) {
            return static_cast<TF>( 1 );
        }
        if ( cl < static_cast<TF>( 0.0031308 ) ) {
            return static_cast<TF>( 12.92 ) * cl;
        }
        return static_cast<TF>( 1.055 ) * pow( cl, static_cast<TF>( 0.41666 ) ) - static_cast<TF>( 0.055 );
    };
    return packUnorm<TI, TF>( vector3<TF>( delinearize( v[0] ), delinearize( v[1] ), delinearize( v[2] ) ) );
}

/**
 * Unpack a linear srgb color value from (non-linear) fixed-point.
 */
export template <typename TF, typename TI>
requires std::floating_point<TF>&& UnsignedIntegral<TI> auto unpackSrgb( const vector3<TI>& v ) -> vector3<TF> {
    const auto linearize = []( TF cs ) -> TF {
        using std::pow;
        if ( cs <= static_cast<TF>( 0.04045 ) ) {
            return cs / static_cast<TF>( 12.92 );
        }
        return pow( ( cs + static_cast<TF>( 0.055 ) ) / static_cast<TF>( 1.055 ), static_cast<TF>( 2.4 ) );
    };
    const vector3<TF> temp = unpackUnorm<TF, TI>( v );
    return vector3<TF>( linearize( temp[0] ), linearize( temp[1] ), linearize( temp[2] ) );
}

}  // namespace tire::algebra

// NOTE: namespace std!!!
namespace std {

// Structured binding for vector3f

export template <>
struct tuple_size<tire::algebra::vector3f> : std::integral_constant<size_t, 3> {};

// Structured binding for vector3d

export template <>
struct tuple_size<tire::algebra::vector3d> : std::integral_constant<size_t, 3> {};

export template <size_t I, typename T>
requires tire::algebra::Numerical<T> struct tuple_element<I, tire::algebra::vector3<T>> {
    using type = T;
};

}  // namespace std
