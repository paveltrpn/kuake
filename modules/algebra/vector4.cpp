module;

#include <array>
#include <cmath>
#include <concepts>
#include <cstddef>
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

    static constexpr size_t size = 4;

    template <typename U>
    using rebind = vector4<U>;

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

// Pack a linear srgba color value to (non-linear) fixed-point.
// Alpha is unpacked as is and is not delinearized.
export template <typename TI, typename TF>
requires UnsignedIntegral<TI>&& std::floating_point<TF> auto packSrgba( const vector4<TF>& v ) -> vector4<TI> {
    const vector3<TI> temp = packSrgb<TI, TF>( vector3<TF>( v[0], v[1], v[2] ) );
    return vector4<TI>( temp[0], temp[1], temp[2], packUnorm<TI, TF>( v[3] ) );
}

// Unpack a linear srgb color value from (non-linear) fixed-point.
// Alpha is unpacked as is and is not linearized.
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
