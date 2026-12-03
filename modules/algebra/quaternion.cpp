module;

#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>
#include <sstream>
#include <string>
#include <tuple>

export module algebra : quaternion;

import : concepts;
import : common;
import : vector3;

namespace tire::algebra {

// ============================================================================
// ======================= quaternion =========================================
// ============================================================================

export template <Numerical T>
class quaternion {
public:
    using value_type = T;

    quaternion()
        : _real{ value_type{ 0 } }
        , _imag{} {
        //
    }

    explicit quaternion( const value_type& real )
        : _real{ real }
        , _imag{} {
        //
    }

    explicit quaternion( const vector3<value_type>& imag )
        : _real{ T{ 0 } }
        , _imag{ imag } {
        //
    }

    quaternion( T real, const vector3<value_type>& imag )
        : _real{ real }
        , _imag{ imag } {
        //
    }

    quaternion( const quaternion& ) = default;
    quaternion( quaternion&& ) = default;

    auto operator=( const quaternion& ) -> quaternion& = default;
    auto operator=( quaternion&& ) -> quaternion& = default;

    ~quaternion() = default;

    [[nodiscard]]
    auto real() -> value_type& {
        //
        return _real;
    }

    [[nodiscard]]
    auto real() const -> const T& {
        //
        return _real;
    }

    [[nodiscard]]
    auto imag() -> vector3<T>& {
        //
        return _imag;
    }

    [[nodiscard]]
    auto imag() const -> const vector3<T>& {
        //
        return _imag;
    }

    [[nodiscard]]
    auto operator+( const quaternion<T>& q ) const -> quaternion<T> {
        //
        return quaternion<T>{ _real + q._real, _imag + q._imag };
    }

    [[nodiscard]]
    auto operator+( const vector3<T>& v ) const -> quaternion<T> {
        //
        return quaternion<T>{ _real, _imag + v };
    }

    [[nodiscard]]
    auto operator+( const T& a ) const -> quaternion<T> {
        //
        return quaternion<T>{ _real + a, _imag };
    }

    [[nodiscard]]
    auto operator-( const quaternion<T>& q ) const -> quaternion<T> {
        //
        return quaternion<T>{ _real - q._real, _imag - q._imag };
    }

    [[nodiscard]]
    auto operator-( const vector3<T>& v ) const -> quaternion<T> {
        //
        return quaternion<T>{ _real, _imag - v };
    }

    [[nodiscard]]
    auto operator-( const T& a ) const -> quaternion<T> {
        //
        return quaternion<T>{ _real - a, _imag };
    }

    [[nodiscard]]
    auto operator*( const quaternion<T>& q ) const -> quaternion<T> {
        //
        return quaternion<T>{ _real * q._real - dot( _imag, q._imag ),
                              _real * q._imag + q._real * _imag + cross( _imag, q._imag ) };
    }

    [[nodiscard]]
    auto operator*( const vector3<T>& v ) const -> quaternion<T> {
        //
        return quaternion<T>{ -dot( _imag, v ), _real * v + cross( _imag, v ) };
    }

    [[nodiscard]]
    auto operator*( const T& a ) const -> quaternion<T> {
        //
        return quaternion<T>{ _real * a, _imag * a };
    }

    [[nodiscard]] auto operator/( const T& a ) const -> quaternion<T> { return quaternion<T>{ _real / a, _imag / a }; }

    auto operator+=( const quaternion<T>& q ) -> quaternion<T>& {
        _real += q._real;
        _imag += q._imag;
        return *this;
    }

    auto operator-=( const quaternion<T>& q ) -> quaternion<T>& {
        _real -= q._real;
        _imag -= q._imag;
        return *this;
    }

    auto operator*=( const quaternion<T>& q ) -> quaternion<T>& {
        *this = *this * q;
        return *this;
    }

    [[nodiscard]]
    auto operator==( const quaternion<T>& q ) const -> bool {
        if ( _real != q._real ) {
            return false;
        }

        if ( _imag != q._imag ) {
            return false;
        }

        return true;
    }

    [[nodiscard]]
    auto operator==( const T& a ) const -> bool {
        if ( _real != a ) {
            return false;
        }

        if ( _imag != vector3<T>{} ) {
            return false;
        }

        return true;
    }

    [[nodiscard]]
    auto operator==( const vector3<T>& v ) const -> bool {
        if ( _real != T{ 0 } ) {
            return false;
        }

        if ( _imag != v ) {
            return false;
        }

        return true;
    }

    [[nodiscard]]
    auto operator!=( const quaternion<T>& q ) const -> bool {
        if ( _real != q._real ) {
            return true;
        }

        if ( _imag != q._imag ) {
            return true;
        }

        return false;
    }

private:
    T _real;
    vector3<T> _imag;
};

export template <Numerical T>
[[nodiscard]] auto operator*( const T& a, const quaternion<T>& q ) -> quaternion<T> {
    return quaternion<T>{ a * q.real(), a * q.imag() };
}

export template <Numerical T>
[[nodiscard]] auto operator*( const vector3<T>& v, const quaternion<T>& q ) -> quaternion<T> {
    return quaternion<T>{ -dot( v, q.imag() ), q.real() * v + cross( v, q.imag() ) };
}

export template <Numerical T>
[[nodiscard]] auto operator+( vector3<T> v, const quaternion<T>& q ) -> quaternion<T> {
    return quaternion<T>{ q.real(), v + q.imag() };
}

export template <Numerical T>
[[nodiscard]] auto operator+( const T& a, const quaternion<T>& q ) -> quaternion<T> {
    return quaternion<T>{ a + q.real(), q.imag() };
}

export template <Numerical T>
[[nodiscard]] auto operator-( const quaternion<T>& q ) -> quaternion<T> {
    return quaternion<T>{ -q.real(), -q.imag() };
}

export template <Numerical T>
[[nodiscard]] auto operator-( const T& a, const quaternion<T>& q ) -> quaternion<T> {
    return quaternion<T>{ a - q.real(), -q.imag() };
}

export template <Numerical T>
[[nodiscard]] auto operator-( const vector3<T>& v, const quaternion<T>& q ) -> quaternion<T> {
    return quaternion<T>{ -q.real(), v - q.imag() };
}

export template <Numerical T>
auto operator<<( std::ostream& os, const quaternion<T>& q ) -> std::ostream& {
    os << '(' << q.real() << ',' << q.imag() << ')';
    return os;
}

export template <Numerical T>
auto operator>>( std::istream& is, quaternion<T>& q ) -> std::istream& {
    char ch = 0;
    is >> ch >> q.real() >> ch >> q.imag() >> ch;
    return is;
}

export template <Numerical T>
[[nodiscard]] auto toString( const quaternion<T>& q ) -> std::string {
    std::stringstream ss{};
    ss << q;
    return ss.str();
}

export template <Numerical T>
[[nodiscard]] auto norm( const quaternion<T>& q ) -> T {
    return q.real() * q.real() + dot( q.imag(), q.imag() );
}

export template <Numerical T>
[[nodiscard]] auto abs( const quaternion<T>& q ) -> T {
    using std::sqrt;
    return sqrt( norm( q ) );
}

export template <Numerical T>
[[nodiscard]] auto normalize( const quaternion<T>& q ) -> quaternion<T> {
    return q / abs( q );
}

export template <Numerical T>
[[nodiscard]] auto conj( const quaternion<T>& q ) -> quaternion<T> {
    return quaternion<T>{ q.real(), -q.imag() };
}

export template <Numerical T>
[[nodiscard]] auto quaternionRotate( const T& angle, const vector3<T>& axis ) -> quaternion<T> {
    using std::cos;
    using std::sin;

    const T a = angle / T{ 2 };
    return quaternion<T>{ cos( a ), sin( a ) * axis };
}

// From euler
export template <Numerical T>
[[nodiscard]] auto quaternionRotate( const vector3<T>& angle ) -> quaternion<T> {
    using std::cos;
    using std::sin;

    const T a1 = angle[0] / T{ 2 };
    const T a2 = angle[1] / T{ 2 };
    const T a3 = angle[2] / T{ 2 };

    const T sx = sin( a1 );
    const T cx = cos( a1 );
    const T sy = sin( a2 );
    const T cy = cos( a2 );
    const T sz = sin( a3 );
    const T cz = cos( a3 );

    return quaternion<T>{
        cx * cy * cz + sx * sy * sz,
        vector3<T>{ cy * cz * sx - cx * sy * sz, cx * cz * sy + cy * sx * sz, -cz * sx * sy + cx * cy * sz } };
}

export template <Numerical T>
[[nodiscard]] auto decomposeRotate( const quaternion<T>& q ) -> std::tuple<T, vector3<T>> {
    using std::acos;
    using std::max;
    using std::sqrt;

    const T zero = static_cast<T>( 0 );
    const T one = static_cast<T>( 1 );
    const T two = static_cast<T>( 2 );

    return std::make_tuple( two * acos( std::min<T>( std::max<T>( q.real(), -one ), one ) ),
                            q.imag() / sqrt( max( zero, one - q.real() * q.real() ) ) );
}

export template <Numerical T>
[[nodiscard]] auto mix( const quaternion<T>& q1, const quaternion<T>& q2, const T& a ) -> quaternion<T> {
    return ( T{ 1 } - a ) * q1 + a * q2;
}

export template <Numerical T>
[[nodiscard]] auto transform( const quaternion<T>& q, const vector3<T>& v ) -> vector3<T> {
    const vector3<T> temp = T{ 2 } * cross( q.imag(), v );
    return v + q.real() * temp + cross( q.imag(), temp );
}

export template <Numerical T>
[[nodiscard]] auto inverse( const quaternion<T>& q ) -> quaternion<T> {
    return conj( q ) / norm( q );
}

export template <Numerical T1, Numerical T2>
[[nodiscard]] auto staticQuaternionCast( const quaternion<T2>& q ) -> quaternion<T1> {
    return quaternion<T1>{ static_cast<T1>( q.real() ), staticVectorCast<T1>( q.imag() ) };
}

}  // namespace tire::algebra
