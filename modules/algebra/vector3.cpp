module;

#include <array>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <utility>

export module algebra : vector3;

import : concepts;
import : common;

namespace tire::algebra {

// ============================================================================
// ======================= vector3 ============================================
// ============================================================================

export template <typename T>
requires Numerical<T> struct vector3 final {
    using value_type = T;
    using self = vector3<value_type>;

    static constexpr size_t size = 3;

    template <typename U>
    using rebind = vector3<U>;

    vector3() = default;

    vector3( value_type x, value_type y, value_type z )
        : _data{ x, y, z } {
        //
    }

    vector3( const std::array<value_type, 3>& arr )
        : _data{ arr[0], arr[1], arr[2] } {
        //
    }

    // From vec_t[3] (aka float[3]) constructor.
    vector3( const float arr[3] )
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

    [[nodiscard]]
    auto isFinite() const -> bool {
        for ( size_t i{}; i < size; ++i ) {
            if ( !std::isfinite( _data[i] ) ) {
                return false;
            }
        }

        return true;
    }

    [[nodiscard]]
    auto anyGreater( const self& rhs ) const -> bool {
        for ( size_t i{}; i < size; ++i ) {
            if ( _data[i] > rhs._data[i] ) {
                return true;
            }
        }

        return false;
    }

    [[nodiscard]]
    auto anyLess( const self& rhs ) const -> bool {
        return rhs.anyGreater( *this );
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
        return std::sqrt( sqLength() );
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
export using vector3i = vector3<int32_t>;

// Quake 1 packed version.
export using vector3u8 = vector3<uint8_t>;

export using vector3i16 = vector3<int16_t>;

// Free functions.

// Converts Quake pitch, yaw, and roll angles in degrees to forward, right, and up basis vectors.
export auto angleVectors( const vector3f& angles ) -> std::tuple<vector3f, vector3f, vector3f> {
    using std::cos;
    using std::sin;

    const auto pitch = degToRad( angles[0] );
    const auto yaw = degToRad( angles[1] );
    const auto roll = degToRad( angles[2] );

    const auto sp = sin( pitch );
    const auto cp = cos( pitch );
    const auto sy = sin( yaw );
    const auto cy = cos( yaw );
    const auto sr = sin( roll );
    const auto cr = cos( roll );

    const auto forward = vector3f{ cp * cy, cp * sy, -sp };
    const auto right = vector3f{ -sr * sp * cy + cr * sy, -sr * sp * sy - cr * cy, -sr * cp };
    const auto up = vector3f{ cr * sp * cy + sr * sy, cr * sp * sy - sr * cy, cr * cp };

    return std::make_tuple( forward, right, up );
}

export template <typename T>
requires Numerical<T> auto cross( const vector3<T>& v1, const vector3<T>& v2 ) -> vector3<T> {
    return vector3<T>{ v1[1] * v2[2] - v1[2] * v2[1], v1[2] * v2[0] - v1[0] * v2[2], v1[0] * v2[1] - v1[1] * v2[0] };
}

export template <typename T>
requires Numerical<T> auto area( const vector3<T>& p1, const vector3<T>& p2, const vector3<T>& p3 ) -> T {
    return length( cross( p2 - p1, p3 - p1 ) ) / T{ 2 };
}

export template <typename T>
requires Numerical<T> auto normal( const vector3<T>& p1, const vector3<T>& p2, const vector3<T>& p3 ) -> vector3<T> {
    return normalize( cross( p2 - p1, p3 - p1 ) );
}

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
    return packUnorm<TI>( vector3<TF>( delinearize( v[0] ), delinearize( v[1] ), delinearize( v[2] ) ) );
}

export template <typename TF, typename TI>
requires std::floating_point<TF>&& UnsignedIntegral<TI> auto unpackSrgb( const vector3<TI>& v ) -> vector3<TF> {
    const auto linearize = []( TF cs ) -> TF {
        using std::pow;
        if ( cs <= static_cast<TF>( 0.04045 ) ) {
            return cs / static_cast<TF>( 12.92 );
        }
        return pow( ( cs + static_cast<TF>( 0.055 ) ) / static_cast<TF>( 1.055 ), static_cast<TF>( 2.4 ) );
    };
    const vector3<TF> temp = unpackUnorm<TF>( v );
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
