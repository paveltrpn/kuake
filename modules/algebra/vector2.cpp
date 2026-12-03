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

export module algebra : vector2;

import : concepts;
import : common;
import : util;

namespace tire::algebra {

// ============================================================================
// ====================== vector2 =============================================
// ============================================================================

export template <typename T>
requires Numerical<T> struct vector2 final {
    using value_type = T;
    using self = vector2<value_type>;

    vector2() = default;

    vector2( value_type x, value_type y )
        : _data{ x, y } {
        //
    }

    vector2( const std::array<value_type, 2>& arr )
        : _data{ arr[0], arr[1] } {
        //
    }

    vector2( const self& rhs ) = default;
    vector2( self&& rhs ) = default;

    auto operator=( const self& rhs ) -> self& = default;
    auto operator=( self&& rhs ) -> self& = default;

    ~vector2() = default;

    auto x() const -> value_type {
        //
        return _data[0];
    }

    auto y() const -> value_type {
        //
        return _data[1];
    }

    auto plus( const self& b ) -> void {
        _data[0] += b._data[0];
        _data[1] += b._data[1];
    }

    auto minus( const self& b ) -> void {
        _data[0] -= b._data[0];
        _data[1] -= b._data[1];
    }

    template <typename U>
    auto scaleSelf( U factor ) -> void {
        _data[0] *= factor;
        _data[1] *= factor;
    }

    template <typename U>
    auto scale( U factor ) -> self {
        const auto x = _data[0] * factor;
        const auto y = _data[1] * factor;
        return { value_type( x ), value_type( y ) };
    }

    auto dot( const self& b ) const -> value_type { return _data[0] * b._data[0] + _data[1] * b._data[1]; }

    auto sqLength() const -> value_type { return dot( *this ); }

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
        return *this;
    }

    // Component-wise subtraction.
    friend auto operator-( const self& lhs, const self& rhs ) -> self {
        auto rt = lhs;
        rt.minus( rhs );
        return rt;
    }

    // Component-wise subtraction with a scalar.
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
        return *this;
    }

    // Component-wise multiplication.
    friend auto operator*( const self& lhs, const self& rhs ) -> self {
        auto rt = lhs;
        rt *= rhs;
        return rt;
    }

    // Component-wise multiplication with a scalar.
    friend auto operator*( const self& lhs, const value_type& s ) -> self {
        auto rt = lhs;
        rt *= s;
        return rt;
    }

    auto operator*=( const self& rhs ) -> self& {
        _data[0] *= rhs._data[0];
        _data[1] *= rhs._data[1];
        return *this;
    }

    auto operator*=( const value_type& s ) -> self& {
        _data[0] *= s;
        _data[1] *= s;
        return *this;
    }

    // Component-wise division.
    friend auto operator/( const self& lhs, const self& rhs ) -> self {
        auto rt = lhs;
        rt /= rhs;
        return rt;
    }

    // Component-wise division by a scalar.
    friend auto operator/( const self& lhs, const value_type& s ) -> self {
        auto rt = lhs;
        rt /= s;
        return rt;
    }

    auto operator/=( const self& rhs ) -> self& {
        _data[0] /= rhs._data[0];
        _data[1] /= rhs._data[1];
        return *this;
    }

    auto operator/=( const value_type& s ) -> self& {
        _data[0] /= s;
        _data[1] /= s;
        return *this;
    }

    // Negates all components.
    friend auto operator-( const self& v ) -> self {
        //
        return self{ -v._data[0], -v._data[1] };
    }

    // Vectors are equal if all of the corresponding components are equal.
    friend auto operator==( const self& lhs, const self& rhs ) -> bool {
        if ( lhs._data[0] != rhs._data[0] ) {
            return false;
        }

        if ( lhs._data[1] != rhs._data[1] ) {
            return false;
        }

        return true;
    }

    // Vectors are not equal if any of the corresponding components are not equal.
    friend auto operator!=( const self& lhs, const self& rhs ) -> bool {
        if ( lhs._data[0] != rhs._data[0] ) {
            return true;
        }

        if ( lhs._data[1] != rhs._data[1] ) {
            return true;
        }

        return false;
    }

    // Internal data pointer getter.
    auto data() -> value_type* {
        //
        return &_data[0];
    }

    auto data() const -> const value_type* {
        //
        return &_data[0];
    }

    // std::get overload for structured binding vector2 types.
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
    std::array<value_type, 2> _data{};
};

export using vector2l = vector2<long long>;
export using vector2f = vector2<float>;
export using vector2d = vector2<double>;

// Free functions.

export template <typename T>
requires Numerical<T> auto operator+( const T& a, const vector2<T>& v ) -> vector2<T> {
    return vector2<T>{ a + v[0], a + v[1] };
}

export template <typename T>
requires Numerical<T> auto operator-( const T& a, const vector2<T>& v ) -> vector2<T> {
    return vector2<T>{ a - v[0], a - v[1] };
}

export template <typename T>
requires Numerical<T> auto operator*( const T& a, const vector2<T>& v ) -> vector2<T> {
    return vector2<T>{ a * v[0], a * v[1] };
}

export template <typename T>
requires Numerical<T> auto operator/( const T& a, const vector2<T>& v ) -> vector2<T> {
    return vector2<T>{ a / v[0], a / v[1] };
}

export template <typename T>
requires Numerical<T> auto operator<<( std::ostream& os, const vector2<T>& v ) -> std::ostream& {
    os << '(' << v[0] << ',' << v[1] << ')';
    return os;
}

export template <typename T>
requires Numerical<T> auto operator>>( std::istream& is, vector2<T>& v ) -> std::istream& {
    char tmp{};
    is >> tmp;
    is >> v[0];
    is >> tmp;
    is >> v[1];
    is >> tmp;
    return is;
}

export template <typename T>
requires Numerical<T> auto toString( const vector2<T>& v ) -> std::string {
    std::stringstream ss{};
    ss << v;
    return ss.str();
}

export template <typename T>
requires Numerical<T> auto dot( const vector2<T>& v1, const vector2<T>& v2 ) -> T {
    return v1[0] * v2[0] + v1[1] * v2[1];
}

export template <typename T>
requires Numerical<T> auto perpDot( const vector2<T>& v1, const vector2<T>& v2 ) -> T {
    return v1[0] * v2[1] - v1[1] * v2[0];
}

export template <typename T>
requires Numerical<T> auto cross( const vector2<T>& v ) -> vector2<T> {
    return vector2<T>{ -v[1], v[0] };
}

export template <typename T>
requires Numerical<T> auto length( const vector2<T>& v ) -> T {
    using std::sqrt;
    return sqrt( dot( v, v ) );
}

export template <typename T>
requires Numerical<T> auto normalize( const vector2<T>& v ) -> vector2<T> {
    return v / length( v );
}

export template <typename T>
requires Numerical<T> auto distance( const vector2<T>& p1, const vector2<T>& p2 ) -> T {
    return length( p2 - p1 );
}

export template <typename T>
requires Numerical<T> auto reflect( const vector2<T>& v, const vector2<T>& n ) -> vector2<T> {
    return v - T{ 2 } * dot( v, n ) * n;
}

export template <typename T>
requires Numerical<T> auto project( const vector2<T>& v, const vector2<T>& u ) -> vector2<T> {
    return dot( v, u ) / dot( u, u ) * u;
}

export template <typename T>
requires Numerical<T> auto refract( const vector2<T>& v, const vector2<T>& n, const T& eta ) -> vector2<T> {
    using std::sqrt;
    T d = dot( n, v );
    T k = T{ 1 } - eta * eta * ( T{ 1 } - d * d );
    if ( k < T{ 0 } ) {
        return vector2<T>{};
    }
    return eta * v - ( eta * d + sqrt( k ) ) * n;
}

export template <typename T>
requires Numerical<T> auto mix( const vector2<T>& v1, const vector2<T>& v2, const T& a ) -> vector2<T> {
    return ( T{ 1 } - a ) * v1 + a * v2;
}

export template <typename T>
requires Numerical<T> auto mix( const vector2<T>& v1, const vector2<T>& v2, const vector2<T>& a ) -> vector2<T> {
    return ( vector2<T>{ T{ 1 }, T{ 1 } } - a ) * v1 + a * v2;
}

export template <typename T>
requires Numerical<T> auto angle( const vector2<T>& v1, const vector2<T>& v2 ) -> T {
    using std::acos;
    using std::numeric_limits;
    using std::sqrt;

    const T len = sqrt( dot( v1, v1 ) * dot( v2, v2 ) );
    if ( len <= numeric_limits<T>::epsilon() ) {
        return T{ 0 };
    }
    return acos( clamp( dot( v1, v2 ) / len, T{ -1 }, T{ 1 } ) );
}

export template <typename T>
requires Numerical<T> auto slerp( const vector2<T>& v1, const vector2<T>& v2, const T& a ) -> vector2<T> {
    using std::sin;
    const T theta = angle( v1, v2 );
    const T sine = sin( theta );
    return sin( ( T{ 1 } - a ) * theta ) / sine * v1 + sin( a * theta ) / sine * v2;
}

export template <typename T>
requires Numerical<T> auto min( const vector2<T>& v1, const vector2<T>& v2 ) -> vector2<T> {
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        if ( v1[i] < v2[i] ) {
            temp[i] = v1[i];
        } else {
            temp[i] = v2[i];
        }
    }
    return temp;
}

export template <typename T>
requires Numerical<T> auto min( const vector2<T>& v, const T& a ) -> vector2<T> {
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        if ( v[i] < a ) {
            temp[i] = v[i];
        } else {
            temp[i] = a;
        }
    }
    return temp;
}

export template <typename T>
requires Numerical<T> auto max( const vector2<T>& v1, const vector2<T>& v2 ) -> vector2<T> {
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        if ( v1[i] > v2[i] ) {
            temp[i] = v1[i];
        } else {
            temp[i] = v2[i];
        }
    }
    return temp;
}

export template <typename T>
requires Numerical<T> auto max( const vector2<T>& v, const T& a ) -> vector2<T> {
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        if ( v[i] > a ) {
            temp[i] = v[i];
        } else {
            temp[i] = a;
        }
    }
    return temp;
}

export template <typename T>
requires Numerical<T> auto clamp( const vector2<T>& v, const vector2<T>& minVal, const vector2<T>& maxVal )
    -> vector2<T> {
    return min( max( v, minVal ), maxVal );
}

export template <typename T>
requires Numerical<T> auto clamp( const vector2<T>& v, const T& minVal, const T& maxVal ) -> vector2<T> {
    return min( max( v, minVal ), maxVal );
}

export template <typename T>
requires Numerical<T> auto sin( const vector2<T>& v ) -> vector2<T> {
    using std::sin;
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = sin( v[i] );
    }
    return temp;
}

export template <typename T>
requires Numerical<T> auto cos( const vector2<T>& v ) -> vector2<T> {
    using std::cos;
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = cos( v[i] );
    }
    return temp;
}

export template <typename T>
requires Numerical<T> auto tan( const vector2<T>& v ) -> vector2<T> {
    using std::tan;
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = tan( v[i] );
    }
    return temp;
}

export template <typename T>
requires Numerical<T> auto asin( const vector2<T>& v ) -> vector2<T> {
    using std::asin;
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = asin( v[i] );
    }
    return temp;
}

export template <typename T>
requires Numerical<T> auto acos( const vector2<T>& v ) -> vector2<T> {
    using std::acos;
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = acos( v[i] );
    }
    return temp;
}

export template <typename T>
requires Numerical<T> auto atan( const vector2<T>& v ) -> vector2<T> {
    using std::atan;
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = atan( v[i] );
    }
    return temp;
}

export template <typename T>
requires Numerical<T> auto sqrt( const vector2<T>& v ) -> vector2<T> {
    using std::sqrt;
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = sqrt( v[i] );
    }
    return temp;
}

export template <typename T>
requires Numerical<T> auto abs( const vector2<T>& v ) -> vector2<T> {
    using std::abs;
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = abs( v[i] );
    }
    return temp;
}

export template <typename T>
requires Numerical<T> auto pow( const vector2<T>& v1, const vector2<T>& v2 ) -> vector2<T> {
    using std::pow;
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = pow( v1[i], v2[i] );
    }
    return temp;
}

export template <typename T>
requires Numerical<T> auto exp( const vector2<T>& v ) -> vector2<T> {
    using std::exp;
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = exp( v[i] );
    }
    return temp;
}

export template <typename T>
requires Numerical<T> auto log( const vector2<T>& v ) -> vector2<T> {
    using std::log;
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = log( v[i] );
    }
    return temp;
}

export template <std::floating_point T>
auto degToRad( const vector2<T>& v ) -> vector2<T> {
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = degToRad( v[i] );
    }
    return temp;
}

export template <std::floating_point T>
auto radToDeg( const vector2<T>& v ) -> vector2<T> {
    auto temp = vector2<T>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = radToDeg( v[i] );
    }
    return temp;
}

export template <typename T1, typename T2>
requires Numerical<T1>&& Numerical<T2> auto staticVectorCast( const vector2<T2>& v ) -> vector2<T1> {
    auto temp = vector2<T1>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = static_cast<T1>( v[i] );
    }
    return temp;
}

export template <std::floating_point TF, UnsignedIntegral TI>
auto unpackUnorm( const vector2<TI>& v ) -> vector2<TF> {
    auto temp = vector2<TF>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = unpackUnorm<TF, TI>( v[i] );
    }
    return temp;
}

export template <UnsignedIntegral TI, std::floating_point TF>
auto packUnorm( const vector2<TF>& v ) -> vector2<TI> {
    auto temp = vector2<TI>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = packUnorm<TI, TF>( v[i] );
    }
    return temp;
}

export template <std::floating_point TF, SignedIntegral TI>
auto unpackSnorm( const vector2<TI>& v ) -> vector2<TF> {
    auto temp = vector2<TF>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = unpackSnorm<TF, TI>( v[i] );
    }
    return temp;
}

export template <SignedIntegral TI, std::floating_point TF>
auto packSnorm( const vector2<TF>& v ) -> vector2<TI> {
    auto temp = vector2<TI>{};
    for ( size_t i = 0; i < 2; ++i ) {
        temp[i] = packSnorm<TI, TF>( v[i] );
    }
    return temp;
}

}  // namespace tire::algebra

// NOTE: namespace std!!!
namespace std {

// Structured binding for vector2f

export template <>
struct tuple_size<tire::algebra::vector2f> : std::integral_constant<size_t, 2> {};

// Structured binding for vector2d

export template <>
struct tuple_size<tire::algebra::vector2d> : std::integral_constant<size_t, 2> {};

export template <size_t I, typename T>
requires tire::algebra::Numerical<T> struct tuple_element<I, tire::algebra::vector2<T>> {
    using type = T;
};

}  // namespace std
