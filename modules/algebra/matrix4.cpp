module;

#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <limits>
#include <type_traits>
#include <span>

export module algebra : matrix4;

import : concepts;
import : common;
import : vector3;
import : vector4;

namespace tire::algebra {

// ============================================================================
// ======================== matrix4 ===========================================
// ============================================================================

// Storage convention: OpenGL column-major — data()[c*4 + r] is column c, row r,
// translation lives in data()[12..14]. Matches vsg::mat4 memory layout.
// Column-vector convention: transformed point = M * v.
export template <Numerical T>
struct matrix4 final {
    using value_type = T;
    using self = matrix4<value_type>;
    using reference = value_type&;
    using const_reference = const value_type&;
    using pointer = value_type*;
    using const_pointer = const value_type*;

    explicit matrix4( std::span<value_type, 16> data )
        : _data{ data } {
        //
    }

    matrix4() {
        //
        idtt();
    }

    matrix4( std::initializer_list<value_type> list ) {
        size_t i = 0;

        for ( const auto e : list ) {
            _data[i] = e;
            ++i;
        }
    }

    matrix4( const self& ) = default;
    matrix4( self&& ) = default;

    auto operator=( const self& ) -> self& = default;
    auto operator=( self&& ) -> self& = default;

    ~matrix4() = default;

    [[nodiscard]] auto operator[]( size_t index ) -> reference {
        //
        return _data[index];
    }

    [[nodiscard]] auto operator[]( size_t index ) const -> const_reference {
        //
        return _data[index];
    }

    [[nodiscard]] auto sizeInBytes() const -> size_t {
        //
        return 16 * sizeof( value_type );
    }

    [[nodiscard]] auto order() const -> size_t {
        //
        return 16;
    }

    [[nodiscard]] auto data() -> pointer {
        //
        return _data.data();
    }

    [[nodiscard]] auto data() const -> const_pointer {
        //
        return _data.data();
    }

    auto zero() -> void {
        //
        _data.fill( value_type{ 0 } );
    }

    auto idtt() -> void {
        _data.fill( value_type{ 0 } );

        _data[0] = value_type{ 1 };
        _data[5] = value_type{ 1 };
        _data[10] = value_type{ 1 };
        _data[15] = value_type{ 1 };
    }

    [[nodiscard]]
    auto transpose() const -> self {
        std::array<value_type, 16> tmp{};

        for ( size_t c = 0; c < 4; ++c ) {
            for ( size_t r = 0; r < 4; ++r ) {
                tmp[r * 4 + c] = _data[c * 4 + r];
            }
        }

        return self{ tmp };
    }

    auto transpose_self() -> void {
        const auto tmp = _data;

        for ( size_t c = 0; c < 4; ++c ) {
            for ( size_t r = 0; r < 4; ++r ) {
                _data[r * 4 + c] = tmp[c * 4 + r];
            }
        }
    }

    // Multiplies by rhs from the right: self = self * rhs.
    auto multiply( const self& rhs ) -> void {
        const auto lhs = _data;

        for ( size_t c = 0; c < 4; ++c ) {
            for ( size_t r = 0; r < 4; ++r ) {
                value_type sum{};

                for ( size_t k = 0; k < 4; ++k ) {
                    sum += lhs[k * 4 + r] * rhs._data[c * 4 + k];
                }

                _data[c * 4 + r] = sum;
            }
        }
    }

    auto operator*( const self& rhs ) const -> self {
        auto tmp{ *this };
        tmp.multiply( rhs );
        return tmp;
    }

    [[nodiscard]]
    auto mult_vector3( const vector3<value_type>& v ) const -> vector3<value_type> {
        value_type w{};

        auto rx = v.x() * ( *this )[0] + v.y() * ( *this )[4] + v.z() * ( *this )[8] + ( *this )[12];
        auto ry = v.x() * ( *this )[1] + v.y() * ( *this )[5] + v.z() * ( *this )[9] + ( *this )[13];
        auto rz = v.x() * ( *this )[2] + v.y() * ( *this )[6] + v.z() * ( *this )[10] + ( *this )[14];
        w = v.x() * ( *this )[3] + v.y() * ( *this )[7] + v.z() * ( *this )[11] + ( *this )[15];

        // Normalize if w is different than 1 (convert from homogeneous to Cartesian
        // coordinates).
        if ( w != value_type{ 1 } ) {
            rx /= w;
            ry /= w;
            rz /= w;
        }

        return { value_type( rx ), value_type( ry ), value_type( rz ) };
    }

    [[nodiscard]]
    auto mult_vector4( const vector4<value_type>& v ) const -> vector4<value_type> {
        auto result = vector4<value_type>{};

        for ( size_t r = 0; r < 4; ++r ) {
            value_type sum{};

            for ( size_t c = 0; c < 4; ++c ) {
                sum += _data[c * 4 + r] * v[c];
            }
            result[r] = sum;
        }

        return result;
    }

    // Full 4x4 determinant via cofactor expansion along row 0.
    [[nodiscard]]
    auto determinant() const -> value_type {
        return _data[0] * firstMinor( 0, 0 ) - _data[4] * firstMinor( 1, 0 ) + _data[8] * firstMinor( 2, 0 ) -
               _data[12] * firstMinor( 3, 0 );
    }

    // Angles in radians. Column-major equivalent of the former row-major
    // Rz(yaw)*Rx(pitch)*Rz(roll) composition; transposing flips application
    // order, so the result applies yaw first, then pitch, then roll to a
    // column vector (equivalent to Rz(-roll)*Rx(-pitch)*Rz(-yaw) in the old
    // convention).
    auto rotation( value_type yaw, value_type pitch, value_type roll ) -> void {
        auto siny = std::sin( yaw );
        auto cosy = std::cos( yaw );
        auto sinp = std::sin( pitch );
        auto cosp = std::cos( pitch );
        auto sinr = std::sin( roll );
        auto cosr = std::cos( roll );

        _data[0] = cosy * cosr - siny * cosp * sinr;
        _data[4] = -cosy * sinr - siny * cosp * cosr;
        _data[8] = siny * sinp;
        _data[12] = 0.0;

        _data[1] = siny * cosr + cosy * cosp * sinr;
        _data[5] = -siny * sinr + cosy * cosp * cosr;
        _data[9] = -cosy * sinp;
        _data[13] = 0.0;

        _data[2] = sinp * sinr;
        _data[6] = sinp * cosr;
        _data[10] = cosp;
        _data[14] = 0.0;

        _data[3] = 0.0;
        _data[7] = 0.0;
        _data[11] = 0.0;
        _data[15] = 1.0;
    }

    auto perspective( value_type fov, value_type aspect, value_type near, value_type far ) -> void {
        const auto radFov = degToRad( fov );

        // NOTE: GNU related function sincos()
        // Choose sincos() function according to value_type.
        value_type sinFov{}, cosFov{};
        if constexpr ( std::is_same_v<value_type, double> ) {
            sincos( static_cast<value_type>( 0.5 ) * radFov, &sinFov, &cosFov );
        } else if constexpr ( std::is_same_v<value_type, float> ) {
            sincosf( static_cast<value_type>( 0.5 ) * radFov, &sinFov, &cosFov );
        }

        // value_type tanFov =
        // std::tan( static_cast<value_type>( 0.5 ) * radFov );
        value_type tanFov = sinFov / cosFov;
        value_type focal = static_cast<value_type>( 1.0 ) / tanFov;

        _data[0] = focal / aspect;
        _data[1] = value_type{ 0 };
        _data[2] = value_type{ 0 };
        _data[3] = value_type{ 0 };
        _data[4] = value_type{ 0 };
        _data[5] = focal;
        _data[6] = value_type{ 0 };
        _data[7] = value_type{ 0 };
        _data[8] = value_type{ 0 };
        _data[9] = value_type{ 0 };
        _data[11] = value_type{ -1 };
        _data[12] = value_type{ 0 };
        _data[13] = value_type{ 0 };
        _data[15] = value_type{ 0 };

        if ( far >= std::numeric_limits<value_type>::epsilon() ) {
            value_type nf{ static_cast<value_type>( 1.0 ) / ( far - near ) };
            _data[10] = -( far + near ) * nf;
            _data[14] = -( 2.0 * far * near ) * nf;
        } else {
            _data[10] = value_type{ -1 };
            _data[14] = -2.0 * near;
        }
    }

    auto vperspective( value_type fov, value_type aspect, value_type near, value_type far ) -> void {
        const auto radFov = degToRad( fov );

        // NOTE: GNU related function sincos()
        // Choose sincos() function according to value_type.

        value_type sinFov{}, cosFov{};
        if constexpr ( std::is_same_v<value_type, double> ) {
            sincos( static_cast<value_type>( 0.5 ) * radFov, &sinFov, &cosFov );
        } else if constexpr ( std::is_same_v<value_type, float> ) {
            sincosf( static_cast<value_type>( 0.5 ) * radFov, &sinFov, &cosFov );
        }

        // value_type tanFov = std::tan( value_type{ 0.5 } * radFov );
        value_type tanFov = sinFov / cosFov;
        value_type focal = 1.0 / tanFov;
        value_type nf{ near / ( far - near ) };

        _data[0] = focal / aspect;
        _data[4] = value_type{ 0 };
        _data[8] = value_type{ 0 };
        _data[12] = value_type{ 0 };

        _data[1] = value_type{ 0 };
        _data[5] = -focal;
        _data[9] = value_type{ 0 };
        _data[13] = value_type{ 0 };

        _data[2] = value_type{ 0 };
        _data[6] = value_type{ 0 };
        _data[10] = nf;
        _data[14] = far * nf;

        _data[3] = value_type{ 0 };
        _data[7] = value_type{ 0 };
        _data[11] = value_type{ -1 };
        _data[15] = value_type{ 0 };

        // TODO: Check and write in transpose version.
        /*
            const matrix4<value_type> inverse;
            inverse[0] = aspect / focal;
            inverse[1] = value_type{ 0 };
            inverse[2] = value_type{ 0 };
            inverse[3] = value_type{ 0 };

            inverse[4] = value_type{ 0 };
            inverse[5] = 1 / -focal;
            inverse[6] = value_type{ 0 };
            inverse[7] = value_type{ 0 };

            inverse[8] = value_type{ 0 };
            inverse[9] = value_type{ 0 };
            inverse[10] = value_type{ 0 };
            inverse[11] = value_type{ -1 };

            inverse[12] = value_type{ 0 };
            inverse[13] = value_type{ 0 };
            inverse[14] = 1 / ( far * nf );
            inverse[15] = nf / ( far * nf );
            */
    }

    auto vperspective2( value_type fov, value_type aspect, value_type near, value_type far ) -> void {
        const auto radFov = degToRad( fov );

        // NOTE: GNU related function sincos()
        // Choose sincos() function according to value_type.

        value_type sinFov{}, cosFov{};
        if constexpr ( std::is_same_v<value_type, double> ) {
            sincos( static_cast<value_type>( 0.5 ) * radFov, &sinFov, &cosFov );
        } else if constexpr ( std::is_same_v<value_type, float> ) {
            sincosf( static_cast<value_type>( 0.5 ) * radFov, &sinFov, &cosFov );
        }

        // value_type tanFov = std::tan( value_type{ 0.5 } * radFov );
        value_type tanFov = sinFov / cosFov;
        value_type focal = static_cast<value_type>( 1.0 ) / tanFov;
        value_type nf{ far / ( far - near ) };

        _data[0] = focal / aspect;
        _data[1] = value_type{ 0 };
        _data[2] = value_type{ 0 };
        _data[3] = value_type{ 0 };

        _data[4] = value_type{ 0 };
        _data[5] = focal;
        _data[6] = value_type{ 0 };
        _data[7] = value_type{ 0 };

        _data[8] = value_type{ 0 };
        _data[9] = value_type{ 0 };
        _data[10] = nf;
        _data[11] = -near * nf;

        _data[12] = value_type{ 0 };
        _data[13] = value_type{ 0 };
        _data[14] = value_type{ 1 };
        _data[15] = value_type{ 0 };
    }

    auto lookAt( const vector3<value_type>& eye, const vector3<value_type>& target, const vector3<value_type>& up )
        -> void {
        vector3<value_type> eyeDir;

        constexpr value_type floatEps = std::numeric_limits<value_type>::epsilon();
        if ( std::fabs( eye[0] - target[0] ) < floatEps && std::fabs( eye[1] - target[1] ) < floatEps &&
             std::fabs( eye[2] - target[2] ) < floatEps ) {
            return;
        }

        value_type z0 = eye[0] - target[0];
        value_type z1 = eye[1] - target[1];
        value_type z2 = eye[2] - target[2];

        value_type len = 1.0 / std::hypot( z0, z1, z2 );
        z0 *= len;
        z1 *= len;
        z2 *= len;

        value_type x0 = up[1] * z2 - up[2] * z1;
        value_type x1 = up[2] * z0 - up[0] * z2;
        value_type x2 = up[0] * z1 - up[1] * z0;
        len = std::hypot( x0, x1, x2 );
        if ( len == 0.0 ) {
            x0 = 0;
            x1 = 0;
            x2 = 0;
        } else {
            len = 1.0 / len;
            x0 *= len;
            x1 *= len;
            x2 *= len;
        }

        value_type y0 = z1 * x2 - z2 * x1;
        value_type y1 = z2 * x0 - z0 * x2;
        value_type y2 = z0 * x1 - z1 * x0;

        len = std::hypot( y0, y1, y2 );
        if ( len == 0.0 ) {
            y0 = 0;
            y1 = 0;
            y2 = 0;
        } else {
            len = 1.0 / len;
            y0 *= len;
            y1 *= len;
            y2 *= len;
        }

        _data[0] = x0;
        _data[1] = y0;
        _data[2] = z0;
        _data[3] = 0.0;
        _data[4] = x1;
        _data[5] = y1;
        _data[6] = z1;
        _data[7] = 0.0;
        _data[8] = x2;
        _data[9] = y2;
        _data[10] = z2;
        _data[11] = 0.0;
        _data[12] = -( x0 * eye[0] + x1 * eye[1] + x2 * eye[2] );
        _data[13] = -( y0 * eye[0] + y1 * eye[1] + y2 * eye[2] );
        _data[14] = -( z0 * eye[0] + z1 * eye[1] + z2 * eye[2] );
        _data[15] = 1.0;
    }

    auto orthographic( value_type left, value_type right, value_type bottom, value_type top, value_type near,
                       value_type far ) -> void {
        _data[0] = 2.0 / ( right - left );
        _data[1] = 0.0;
        _data[2] = 0.0;
        _data[3] = 0.0;

        _data[4] = 0.0;
        _data[5] = 2.0 / ( top - bottom );
        _data[6] = 0.0;
        _data[7] = 0.0;

        _data[8] = 0.0;
        _data[9] = 0.0;
        _data[10] = -2.0 / ( far - near );
        _data[11] = 0.0;

        _data[12] = -( right + left ) / ( right - left );
        _data[13] = -( top + bottom ) / ( top - bottom );
        _data[14] = -( far + near ) / ( far - near );
        _data[15] = 1.0;
    }

    auto scale( const vector3<value_type>& offset ) -> void {
        idtt();

        _data[0] = offset.x();
        _data[5] = offset.y();
        _data[10] = offset.z();
    }

    auto translate( const vector3<value_type>& offset ) -> void {
        idtt();

        _data[12] = offset.x();
        _data[13] = offset.y();
        _data[14] = offset.z();
    }

    auto translate( value_type dx, value_type dy, value_type dz ) -> void {
        idtt();

        _data[12] = dx;
        _data[13] = dy;
        _data[14] = dz;
    }

    auto rotation_yaw( value_type angl ) -> void {
        idtt();

        value_type sa{}, ca{};

        auto a = degToRad( angl );

        if constexpr ( std::is_same_v<value_type, double> ) {
            sincos( a, &sa, &ca );
        } else if constexpr ( std::is_same_v<value_type, float> ) {
            sincosf( a, &sa, &ca );
        }

        _data[5] = ca;
        _data[9] = -sa;
        _data[6] = sa;
        _data[10] = ca;
    }

    auto rotation_pitch( value_type angl ) -> void {
        idtt();

        value_type sa{}, ca{};

        auto a = degToRad( angl );

        if constexpr ( std::is_same_v<value_type, double> ) {
            sincos( a, &sa, &ca );
        } else if constexpr ( std::is_same_v<value_type, float> ) {
            sincosf( a, &sa, &ca );
        }

        _data[0] = ca;
        _data[8] = sa;
        _data[2] = -sa;
        _data[10] = ca;
    }

    auto rotation_roll( value_type angl ) -> void {
        idtt();

        value_type sa{}, ca{};

        auto a = degToRad( angl );

        if constexpr ( std::is_same_v<value_type, double> ) {
            sincos( a, &sa, &ca );
        } else if constexpr ( std::is_same_v<value_type, float> ) {
            sincosf( a, &sa, &ca );
        }

        _data[0] = ca;
        _data[4] = -sa;
        _data[1] = sa;
        _data[5] = ca;
    }

    auto euler( value_type yaw, value_type pitch, value_type roll ) -> void {
        self y{};
        self p{};
        self r{};

        y.rotation_yaw( yaw );
        p.rotation_pitch( pitch );
        r.rotation_roll( roll );

        *this = y * p * r;
    }

    auto axis_angle( const vector3<value_type>& ax, value_type phi ) -> void {
        value_type cosphi{};
        value_type sinphi{};
        value_type vxvy{};
        value_type vxvz{};
        value_type vyvz{};
        value_type vx{};
        value_type vy{};
        value_type vz{};

        cosphi = std::cos( degToRad( phi ) );
        sinphi = std::sin( degToRad( phi ) );
        vxvy = ax.x() * ax.y();
        vxvz = ax.x() * ax.z();
        vyvz = ax.y() * ax.z();
        vx = ax.x();
        vy = ax.y();
        vz = ax.z();

        _data[0] = cosphi + ( 1.0 - cosphi ) * vx * vx;
        _data[1] = ( 1.0 - cosphi ) * vxvy + sinphi * vz;
        _data[2] = ( 1.0 - cosphi ) * vxvz - sinphi * vy;
        _data[3] = 0.0f;

        _data[4] = ( 1.0 - cosphi ) * vxvy - sinphi * vz;
        _data[5] = cosphi + ( 1.0 - cosphi ) * vy * vy;
        _data[6] = ( 1.0 - cosphi ) * vyvz + sinphi * vx;
        _data[7] = 0.0f;

        _data[8] = ( 1.0 - cosphi ) * vxvz + sinphi * vy;
        _data[9] = ( 1.0 - cosphi ) * vyvz - sinphi * vx;
        _data[10] = cosphi + ( 1.0 - cosphi ) * vz * vz;
        _data[11] = 0.0f;

        _data[12] = 0.0f;
        _data[13] = 0.0f;
        _data[14] = 0.0f;
        _data[15] = 1.0f;
    }

    // Returns the first minor: determinant of the 3x3 submatrix obtained by
    // removing the given column and row.
    [[nodiscard]]
    auto firstMinor( size_t col, size_t row ) const -> value_type {
        std::array<value_type, 9> sub{};
        size_t i = 0;

        for ( size_t c = 0; c < 4; ++c ) {
            if ( c == col ) {
                continue;
            }

            for ( size_t r = 0; r < 4; ++r ) {
                if ( r == row ) {
                    continue;
                }
                sub[i] = _data[c * 4 + r];
                ++i;
            }
        }

        return sub[0] * ( sub[4] * sub[8] - sub[7] * sub[5] ) - sub[3] * ( sub[1] * sub[8] - sub[7] * sub[2] ) +
               sub[6] * ( sub[1] * sub[5] - sub[4] * sub[2] );
    }

    auto inverse() const -> self {
        const auto det = determinant();

        if ( det == value_type{ 0 } ) {
            return {};
        }

        std::array<value_type, 16> inv{};

        for ( size_t i = 0; i < 4; ++i ) {
            for ( size_t j = 0; j < 4; ++j ) {
                value_type cof = firstMinor( i, j );
                if ( ( i + j ) % 2 != 0 ) {
                    cof = -cof;
                }
                inv[j * 4 + i] = cof / det;
            }
        }
        return self{ inv };
    }

private:
    std::array<value_type, 16> _data{};
};

// Free functions.

export template <typename T>
auto transpose( const matrix4<T>& arg ) -> matrix4<T> {
    return arg.transpose();
}

export template <typename T>
auto translate( T dx, T dy, T dz ) -> matrix4<T> {
    matrix4<T> rt{};
    rt.translate( dx, dy, dz );
    return rt;
}

export template <typename T>
auto translate( vector3<T>& offset ) -> matrix4<T> {
    matrix4<T> rt{};
    rt.translate( offset );
    return rt;
}

export template <typename T>
auto rotate( T dy, T dp, T dr ) -> matrix4<T> {
    matrix4<T> rt;
    rt.euler( dy, dp, dr );
    return rt;
}

export template <typename T>
auto rotate( vector3<T> ax, T phi ) -> matrix4<T> {
    matrix4<T> rt;
    rt.axis_angle( ax, phi );
    return rt;
}

export template <typename T>
auto scale( T dx, T dy, T dz ) -> matrix4<T> {
    matrix4<T> rt;
    rt.scale( { dx, dy, dz } );
    return rt;
}

export template <typename T>
auto perspective( float fov, float aspect, float ncp, float fcp ) -> matrix4<T> {
    matrix4<T> rt;
    rt.perspective( fov, aspect, ncp, fcp );
    return rt;
}

export template <typename T>
auto vperspective( float fov, float aspect, float ncp, float fcp ) -> matrix4<T> {
    matrix4<T> rt;
    rt.vperspective( fov, aspect, ncp, fcp );
    return rt;
}

export template <typename T>
auto vperspective2( float fov, float aspect, float ncp, float fcp ) -> matrix4<T> {
    matrix4<T> rt;
    rt.vperspective2( fov, aspect, ncp, fcp );
    return rt;
}

export template <typename T>
auto orthographic( T left, T right, T bottom, T top, T near, T far ) -> matrix4<T> {
    matrix4<T> rt;
    rt.orthographic( left, right, bottom, top, near, far );
    return rt;
}

export using matrix4l = matrix4<long long>;
export using matrix4f = matrix4<float>;
export using matrix4d = matrix4<double>;

}  // namespace tire::algebra
