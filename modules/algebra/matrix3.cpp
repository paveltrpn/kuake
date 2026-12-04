module;

#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <span>

export module algebra : matrix3;

import : concepts;
import : vector3;

namespace tire::algebra {

// ============================================================================
// ======================== matrix3 ===========================================
// ============================================================================

export template <typename T>
requires Numerical<T> struct matrix3 final {
    using value_type = T;
    using self = matrix3<value_type>;
    using reference = value_type&;
    using const_reference = const value_type&;
    using pointer = value_type*;
    using const_pointer = const value_type*;

    explicit matrix3( std::span<value_type, 9> data )
        : _data{ data } {
        //
    }

    matrix3()
        : _data{ value_type{ 1 } } {
        //
    }

    matrix3( std::initializer_list<value_type> list )
        : _data{ value_type{ 0 } } {
        size_t i = 0;

        for ( const auto e : list ) {
            _data[i] = e;
            ++i;
        }
    }

    matrix3( const self& ) = default;
    matrix3( self&& ) = default;

    auto operator=( const self& ) -> self& = default;
    auto operator=( self&& ) -> self& = default;

    ~matrix3() = default;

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
        return 9 * sizeof( value_type );
    }

    [[nodiscard]] auto order() const -> size_t {
        //
        return 9;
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
        _data[4] = value_type{ 1 };
        _data[8] = value_type{ 1 };
    }

    // Storage convention: column-major, data()[i*3 + j] is column i, row j.
    auto transpose() -> self {
        std::array<value_type, 9> tmp{};

        for ( size_t c = 0; c < 3; ++c ) {
            for ( size_t r = 0; r < 3; ++r ) {
                tmp[r * 3 + c] = _data[c * 3 + r];
            }
        }

        return self{ tmp };
    }

    auto transposeSelf() -> void {
        const auto tmp = _data;

        for ( size_t c = 0; c < 3; ++c ) {
            for ( size_t r = 0; r < 3; ++r ) {
                _data[r * 3 + c] = tmp[c * 3 + r];
            }
        }
    }

    // Multiplies by rhs from the left: self = rhs * self.
    auto multiply( const self& rhs ) -> void {
        const auto lhs = _data;

        for ( size_t c = 0; c < 3; ++c ) {
            for ( size_t r = 0; r < 3; ++r ) {
                value_type sum{};

                for ( size_t k = 0; k < 3; ++k ) {
                    sum += rhs._data[k * 3 + r] * lhs[c * 3 + k];
                }

                _data[c * 3 + r] = sum;
            }
        }
    }

    auto operator*( const self& rhs ) const -> self {
        auto tmp{ *this };
        tmp.multiply( rhs );
        return tmp;
    }

    auto mult_vector3( const vector3<value_type>& v ) -> vector3<value_type> {
        auto result = vector3<value_type>{};

        for ( size_t r = 0; r < 3; ++r ) {
            value_type sum{};

            for ( size_t c = 0; c < 3; ++c ) {
                sum += _data[c * 3 + r] * v[c];
            }

            result[r] = sum;
        }

        return result;
    }

    [[nodiscard]]
    auto determinant() -> value_type {
        return _data[0] * ( _data[4] * _data[8] - _data[7] * _data[5] ) -
               _data[3] * ( _data[1] * _data[8] - _data[7] * _data[2] ) +
               _data[6] * ( _data[1] * _data[5] - _data[4] * _data[2] );
    }

    auto rotation( value_type yaw, value_type pitch, value_type roll ) -> void {
        auto siny = std::sin( yaw );
        auto cosy = std::cos( yaw );
        auto sinp = std::sin( pitch );
        auto cosp = std::cos( pitch );
        auto sinr = std::sin( roll );
        auto cosr = std::cos( roll );

        _data[0] = cosy * cosr - siny * cosp * sinr;
        _data[1] = -cosy * sinr - siny * cosp * cosr;
        _data[2] = siny * sinp;

        _data[3] = siny * cosr + cosy * cosp * sinr;
        _data[4] = -siny * sinr + cosy * cosp * cosr;
        _data[5] = -cosy * sinp;

        _data[6] = sinp * sinr;
        _data[7] = sinp * cosr;
        _data[8] = cosp;
    }

private:
    std::array<value_type, 9> _data;
};

export using matrix3l = matrix3<long long>;
export using matrix3f = matrix3<float>;
export using matrix3d = matrix3<double>;

}  // namespace tire::algebra
