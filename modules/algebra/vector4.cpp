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

export module algebra : vector4;

import : concepts;
import : common;
import : util;
import : vector3;

namespace tire::algebra {

// ============================================================================
// ======================= vector4 ============================================
// ============================================================================

export template <typename T>
requires Numerical<T> struct vector4 final {
    using value_type = T;
    using self = vector4<value_type>;

    vector4() = default;

    vector4( value_type x, value_type y, value_type z, value_type w )
        : _data{ x, y, z, w } {
        //
    }

    vector4( const std::array<value_type, 4>& arr )
        : _data{ arr[0], arr[1], arr[2], arr[3] } {
        //
    }

    vector4( const std::array<value_type, 3>& arr, value_type w = 0.0 )
        : _data{ arr[0], arr[1], arr[2], w } {
        //
    }

    vector4( const vector3<value_type> other, value_type w = 0.0 )
        : _data{ other.x(), other.y(), other.z(), w } {
        //
    }

    vector4( const self& rhs ) = default;
    vector4( self&& rhs ) = default;

    auto operator=( const self& rhs ) -> self& = default;
    auto operator=( self&& rhs ) -> self& = default;

    auto operator=( const vector3<value_type>& other ) -> vector4& {
        _data[0] = other.x();
        _data[1] = other.y();
        _data[2] = other.z();
        _data[3] = 0.0;

        return *this;
    }

    auto operator=( vector3<value_type>&& other ) -> vector4& {
        _data[0] = other.x();
        _data[1] = other.y();
        _data[2] = other.z();
        _data[3] = 0.0;

        return *this;
    }

    ~vector4() = default;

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

    auto w() const -> value_type {
        //
        return _data[3];
    }

    auto plus( const self& b ) -> void {
        _data[0] += b._data[0];
        _data[1] += b._data[1];
        _data[2] += b._data[2];
        _data[3] += b._data[3];
    }

    auto minus( const self& b ) -> void {
        _data[0] -= b._data[0];
        _data[1] -= b._data[1];
        _data[2] -= b._data[2];
        _data[3] -= b._data[3];
    }

    template <typename U>
    auto scaleSelf( U factor ) -> void {
        _data[0] *= factor;
        _data[1] *= factor;
        _data[2] *= factor;
        _data[3] *= factor;
    }

    template <typename U>
    auto scale( U factor ) -> self {
        const auto x = _data[0] * factor;
        const auto y = _data[1] * factor;
        const auto z = _data[2] * factor;
        const auto w = _data[3] * factor;

        return { value_type( x ), value_type( y ), value_type( z ), value_type( w ) };
    }

    auto dot( const self& b ) const -> value_type {
        //
        return _data[0] * b._data[0] + _data[1] * b._data[1] + _data[2] * b._data[2] + _data[3] * b._data[3];
    }

    auto sqLength() const -> value_type {
        //
        return dot( *this );
    }

    auto length() const -> value_type {
        // TODO: call proper square root function for float and double
        return sqrt( sqLength() );
    }

    auto normalizeSelf() -> void {
        const value_type len = length();

        if ( len > 0.0 ) {
            *this = *this / len;
        }
    }

    auto operator[]( size_t index ) -> value_type& {
        //
        return _data[index];
    }

    auto operator[]( size_t index ) const -> const value_type& {
        //
        return _data[index];
    }

    // Component-wise sum.
    friend auto operator+( const self& lhs, const self& rhs ) -> self {
        auto rt = lhs;
        rt.plus( rhs );
        return rt;
    }

    // Component-wise sum with a scalar.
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
        _data[3] += s;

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
        _data[3] -= s;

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
        _data[3] *= rhs._data[3];

        return *this;
    }

    auto operator*=( const value_type& s ) -> self& {
        _data[0] *= s;
        _data[1] *= s;
        _data[2] *= s;
        _data[3] *= s;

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
        _data[3] /= rhs._data[3];
        return *this;
    }

    auto operator/=( const value_type& s ) -> self& {
        _data[0] /= s;
        _data[1] /= s;
        _data[2] /= s;
        _data[3] /= s;
        return *this;
    }

    friend auto operator-( const self& v ) -> self {
        return self{ -v._data[0], -v._data[1], -v._data[2], -v._data[3] };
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

        if ( lhs._data[3] != rhs._data[3] ) {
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

        if ( lhs._data[3] != rhs._data[3] ) {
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
    std::array<value_type, 4> _data{};
};

export using vector4f = vector4<float>;
export using vector4d = vector4<double>;

// Free functions.

/**
 * Component-wise sum with the scalar on the left.
 */
export template <typename T>
requires Numerical<T> auto operator+( const T& a, const vector4<T>& v ) -> vector4<T> {
    return vector4<T>{ a + v[0], a + v[1], a + v[2], a + v[3] };
}

/**
 * Component-wise subtraction with the scalar on the left.
 */
export template <typename T>
requires Numerical<T> auto operator-( const T& a, const vector4<T>& v ) -> vector4<T> {
    return vector4<T>{ a - v[0], a - v[1], a - v[2], a - v[3] };
}

/**
 * Component-wise multiplication with the scalar on the left.
 */
export template <typename T>
requires Numerical<T> auto operator*( const T& a, const vector4<T>& v ) -> vector4<T> {
    return vector4<T>{ a * v[0], a * v[1], a * v[2], a * v[3] };
}

/**
 * Component-wise division with the scalar on the left.
 */
export template <typename T>
requires Numerical<T> auto operator/( const T& a, const vector4<T>& v ) -> vector4<T> {
    return vector4<T>{ a / v[0], a / v[1], a / v[2], a / v[3] };
}

/**
 * Prints the vector to a stream inside brackets components separated by a comma.
 */
export template <typename T>
requires Numerical<T> auto operator<<( std::ostream& os, const vector4<T>& v ) -> std::ostream& {
    os << '(' << v[0] << ',' << v[1] << ',' << v[2] << ',' << v[3] << ')';
    return os;
}

/**
 * Read a vector from a stream.
 * The vector must be inside brackets components separated by a comma.
 */
export template <typename T>
requires Numerical<T> auto operator>>( std::istream& is, vector4<T>& v ) -> std::istream& {
    char tmp{};
    is >> tmp;
    is >> v[0];
    is >> tmp;
    is >> v[1];
    is >> tmp;
    is >> v[2];
    is >> tmp;
    is >> v[3];
    is >> tmp;
    return is;
}

/**
 * Converts a vector to std::string.
 */
export template <typename T>
requires Numerical<T> auto toString( const vector4<T>& v ) -> std::string {
    std::stringstream ss{};
    ss << v;
    return ss.str();
}

/**
 * Dot products of vectors v1 and v2.
 */
export template <typename T>
requires Numerical<T> auto dot( const vector4<T>& v1, const vector4<T>& v2 ) -> T {
    return v1[0] * v2[0] + v1[1] * v2[1] + v1[2] * v2[2] + v1[3] * v2[3];
}

/**
 * Returns the geometric length of the vector.
 */
export template <typename T>
requires Numerical<T> auto length( const vector4<T>& v ) -> T {
    using std::sqrt;
    return sqrt( dot( v, v ) );
}

/**
 * Returns a unit length copy of the vector.
 * The vector must not have a zero length!
 */
export template <typename T>
requires Numerical<T> auto normalize( const vector4<T>& v ) -> vector4<T> {
    return v / length( v );
}

/**
 * Returns the length of the vector from p1 to p2.
 */
export template <typename T>
requires Numerical<T> auto distance( const vector4<T>& p1, const vector4<T>& p2 ) -> T {
    return length( p2 - p1 );
}

/**
 * Calculate the reflection direction for an incident vector.
 * n must be normalized.
 */
export template <typename T>
requires Numerical<T> auto reflect( const vector4<T>& v, const vector4<T>& n ) -> vector4<T> {
    return v - T{ 2 } * dot( v, n ) * n;
}

/**
 * Projects one vector on to another.
 */
export template <typename T>
requires Numerical<T> auto project( const vector4<T>& v, const vector4<T>& u ) -> vector4<T> {
    return dot( v, u ) / dot( u, u ) * u;
}

/**
 * Calculate the refraction direction for an incident vector.
 * @param v The incident vector.
 * @param n The normal vector.
 * @param eta Index of refraction.
 */
export template <typename T>
requires Numerical<T> auto refract( const vector4<T>& v, const vector4<T>& n, const T& eta ) -> vector4<T> {
    using std::sqrt;
    T d = dot( n, v );
    T k = T{ 1 } - eta * eta * ( T{ 1 } - d * d );
    if ( k < T{ 0 } ) {
        return vector4<T>{};
    }
    return eta * v - ( eta * d + sqrt( k ) ) * n;
}

/**
 * Linear interpolation between v1 and v2 using a as factor.
 */
export template <typename T>
requires Numerical<T> auto mix( const vector4<T>& v1, const vector4<T>& v2, const T& a ) -> vector4<T> {
    return ( T{ 1 } - a ) * v1 + a * v2;
}

/**
 * Linear interpolation between v1 and v2 using a as factor.
 */
export template <typename T>
requires Numerical<T> auto mix( const vector4<T>& v1, const vector4<T>& v2, const vector4<T>& a ) -> vector4<T> {
    return ( vector4<T>{ T{ 1 }, T{ 1 }, T{ 1 }, T{ 1 } } - a ) * v1 + a * v2;
}

/**
 * Returns the angle (in radians) between vectors v1 and v2.
 * If v1 or v2 is zero length zero is returned.
 */
export template <typename T>
requires Numerical<T> auto angle( const vector4<T>& v1, const vector4<T>& v2 ) -> T {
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
requires Numerical<T> auto slerp( const vector4<T>& v1, const vector4<T>& v2, const T& a ) -> vector4<T> {
    using std::sin;
    const T theta = angle( v1, v2 );
    const T sine = sin( theta );
    return sin( ( T{ 1 } - a ) * theta ) / sine * v1 + sin( a * theta ) / sine * v2;
}

/**
 * Component-wise min.
 */
export template <typename T>
requires Numerical<T> auto min( const vector4<T>& v1, const vector4<T>& v2 ) -> vector4<T> {
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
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
requires Numerical<T> auto min( const vector4<T>& v, const T& a ) -> vector4<T> {
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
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
requires Numerical<T> auto max( const vector4<T>& v1, const vector4<T>& v2 ) -> vector4<T> {
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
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
requires Numerical<T> auto max( const vector4<T>& v, const T& a ) -> vector4<T> {
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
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
requires Numerical<T> auto clamp( const vector4<T>& v, const vector4<T>& minVal, const vector4<T>& maxVal )
    -> vector4<T> {
    return min( max( v, minVal ), maxVal );
}

/**
 * Constrain components to lie between given values.
 */
export template <typename T>
requires Numerical<T> auto clamp( const vector4<T>& v, const T& minVal, const T& maxVal ) -> vector4<T> {
    return min( max( v, minVal ), maxVal );
}

/**
 * Component-wise sin.
 */
export template <typename T>
requires Numerical<T> auto sin( const vector4<T>& v ) -> vector4<T> {
    using std::sin;
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = sin( v[i] );
    }
    return temp;
}

/**
 * Component-wise cos.
 */
export template <typename T>
requires Numerical<T> auto cos( const vector4<T>& v ) -> vector4<T> {
    using std::cos;
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = cos( v[i] );
    }
    return temp;
}

/**
 * Component-wise tan.
 */
export template <typename T>
requires Numerical<T> auto tan( const vector4<T>& v ) -> vector4<T> {
    using std::tan;
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = tan( v[i] );
    }
    return temp;
}

/**
 * Component-wise asin.
 */
export template <typename T>
requires Numerical<T> auto asin( const vector4<T>& v ) -> vector4<T> {
    using std::asin;
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = asin( v[i] );
    }
    return temp;
}

/**
 * Component-wise acos.
 */
export template <typename T>
requires Numerical<T> auto acos( const vector4<T>& v ) -> vector4<T> {
    using std::acos;
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = acos( v[i] );
    }
    return temp;
}

/**
 * Component-wise atan.
 */
export template <typename T>
requires Numerical<T> auto atan( const vector4<T>& v ) -> vector4<T> {
    using std::atan;
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = atan( v[i] );
    }
    return temp;
}

/**
 * Component-wise sqrt.
 */
export template <typename T>
requires Numerical<T> auto sqrt( const vector4<T>& v ) -> vector4<T> {
    using std::sqrt;
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = sqrt( v[i] );
    }
    return temp;
}

/**
 * Component-wise abs.
 */
export template <typename T>
requires Numerical<T> auto abs( const vector4<T>& v ) -> vector4<T> {
    using std::abs;
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = abs( v[i] );
    }
    return temp;
}

/**
 * Component-wise pow.
 */
export template <typename T>
requires Numerical<T> auto pow( const vector4<T>& v1, const vector4<T>& v2 ) -> vector4<T> {
    using std::pow;
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = pow( v1[i], v2[i] );
    }
    return temp;
}

/**
 * Component-wise exp.
 */
export template <typename T>
requires Numerical<T> auto exp( const vector4<T>& v ) -> vector4<T> {
    using std::exp;
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = exp( v[i] );
    }
    return temp;
}

/**
 * Component-wise log.
 */
export template <typename T>
requires Numerical<T> auto log( const vector4<T>& v ) -> vector4<T> {
    using std::log;
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = log( v[i] );
    }
    return temp;
}

/**
 * Component-wise degToRad.
 */
export template <std::floating_point T>
auto degToRad( const vector4<T>& v ) -> vector4<T> {
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = degToRad( v[i] );
    }
    return temp;
}

/**
 * Component-wise radToDeg.
 */
export template <std::floating_point T>
auto radToDeg( const vector4<T>& v ) -> vector4<T> {
    auto temp = vector4<T>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = radToDeg( v[i] );
    }
    return temp;
}

/**
 * Static cast each component from T2 to T1.
 */
export template <typename T1, typename T2>
requires Numerical<T1>&& Numerical<T2> auto staticVectorCast( const vector4<T2>& v ) -> vector4<T1> {
    auto temp = vector4<T1>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = static_cast<T1>( v[i] );
    }
    return temp;
}

/**
 * Component-wise unpackUnorm.
 */
export template <std::floating_point TF, UnsignedIntegral TI>
auto unpackUnorm( const vector4<TI>& v ) -> vector4<TF> {
    auto temp = vector4<TF>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = unpackUnorm<TF, TI>( v[i] );
    }
    return temp;
}

/**
 * Component-wise packUnorm.
 */
export template <UnsignedIntegral TI, std::floating_point TF>
auto packUnorm( const vector4<TF>& v ) -> vector4<TI> {
    auto temp = vector4<TI>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = packUnorm<TI, TF>( v[i] );
    }
    return temp;
}

/**
 * Component-wise unpackSnorm.
 */
export template <std::floating_point TF, SignedIntegral TI>
auto unpackSnorm( const vector4<TI>& v ) -> vector4<TF> {
    auto temp = vector4<TF>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = unpackSnorm<TF, TI>( v[i] );
    }
    return temp;
}

/**
 * Component-wise packSnorm.
 */
export template <SignedIntegral TI, std::floating_point TF>
auto packSnorm( const vector4<TF>& v ) -> vector4<TI> {
    auto temp = vector4<TI>{};
    for ( size_t i = 0; i < 4; ++i ) {
        temp[i] = packSnorm<TI, TF>( v[i] );
    }
    return temp;
}

/**
 * Pack a linear srgba color value to (non-linear) fixed-point.
 * Alpha is unpacked as is and is not delinearized.
 */
export template <typename TI, typename TF>
requires UnsignedIntegral<TI>&& std::floating_point<TF> auto packSrgba( const vector4<TF>& v ) -> vector4<TI> {
    const vector3<TI> temp = packSrgb<TI, TF>( vector3<TF>( v[0], v[1], v[2] ) );
    return vector4<TI>( temp[0], temp[1], temp[2], packUnorm<TI, TF>( v[3] ) );
}

/**
 * Unpack a linear srgb color value from (non-linear) fixed-point.
 * Alpha is unpacked as is and is not linearized.
 */
export template <typename TF, typename TI>
requires std::floating_point<TF>&& UnsignedIntegral<TI> auto unpackSrgba( const vector4<TI>& v ) -> vector4<TF> {
    const vector3<TF> temp = unpackSrgb<TF, TI>( vector3<TI>( v[0], v[1], v[2] ) );
    return vector4<TF>( temp[0], temp[1], temp[2], unpackUnorm<TF, TI>( v[3] ) );
}

}  // namespace tire::algebra

// NOTE: namespace std!!!
namespace std {

// Structured binding for vector4f

export template <>
struct tuple_size<tire::algebra::vector4f> : std::integral_constant<size_t, 4> {};

// Structured binding for vector4d

export template <>
struct tuple_size<tire::algebra::vector4d> : std::integral_constant<size_t, 4> {};

export template <size_t I, typename T>
requires tire::algebra::Numerical<T> struct tuple_element<I, tire::algebra::vector4<T>> {
    using type = T;
};

}  // namespace std
