module;

#include <array>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <tuple>
#include <utility>

export module algebra : vector2;

import : concepts;

namespace tire::algebra {

// ============================================================================
// ====================== vector2 =============================================
// ============================================================================

export template <typename T>
requires Numerical<T> struct vector2 final {
    using value_type = T;
    using self = vector2<value_type>;

    static constexpr size_t size = 2;

    template <typename U>
    using rebind = vector2<U>;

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
requires Numerical<T> auto perpDot( const vector2<T>& v1, const vector2<T>& v2 ) -> T {
    return v1[0] * v2[1] - v1[1] * v2[0];
}

export template <typename T>
requires Numerical<T> auto cross( const vector2<T>& v ) -> vector2<T> {
    return vector2<T>{ -v[1], v[0] };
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
