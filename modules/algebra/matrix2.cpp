module;

#include <array>
#include <cstddef>
#include <initializer_list>
#include <span>

export module algebra : matrix2;

import : concepts;

namespace tire::algebra {

// ============================================================================
// ======================== matrix2 ===========================================
// ============================================================================

export template <typename T>
requires Numerical<T> struct matrix2 final {
    using value_type = T;
    using self = matrix2<value_type>;
    using reference = value_type&;
    using const_reference = const value_type&;
    using pointer = value_type*;
    using const_pointer = const value_type*;

    explicit matrix2( std::span<value_type, 4> data )
        : _data{ data } {
        //
    }

    matrix2()
        : _data{ value_type{ 1 } } {
        //
    }

    matrix2( std::initializer_list<value_type> list )
        : _data{ value_type{ 0 } } {
        size_t i = 0;
        for ( const auto e : list ) {
            _data[i] = e;
            ++i;
        }
    }

    matrix2( const self& ) = default;
    matrix2( self&& ) = default;

    auto operator=( const self& ) -> self& = default;
    auto operator=( self&& ) -> self& = default;

    ~matrix2() = default;

    [[nodiscard]] auto operator[]( size_t index ) -> reference {
        //
        return _data[index];
    }

    [[nodiscard]] auto operator[]( size_t index ) const -> const_reference {
        //
        return _data[index];
    }

    [[nodiscard]] auto size() -> size_t {
        //
        return 4;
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
        _data[3] = value_type{ 1 };
    }

    // Storage convention: column-major, data()[i*2 + j] is column i, row j.
    [[nodiscard]] auto transpose() -> self {
        std::array<value_type, 4> tmp{};

        for ( size_t c = 0; c < 2; ++c ) {
            for ( size_t r = 0; r < 2; ++r ) {
                tmp[r * 2 + c] = _data[c * 2 + r];
            }
        }

        return self{ tmp };
    }

    auto transposeSelf() -> void {
        const auto tmp = _data;

        for ( size_t c = 0; c < 2; ++c ) {
            for ( size_t r = 0; r < 2; ++r ) {
                _data[r * 2 + c] = tmp[c * 2 + r];
            }
        }
    }

    // Multiplies by rhs from the left: self = rhs * self.
    auto multiply( const self& rhs ) -> void {
        const auto lhs = _data;

        for ( size_t c = 0; c < 2; ++c ) {
            for ( size_t r = 0; r < 2; ++r ) {
                value_type sum{};

                for ( size_t k = 0; k < 2; ++k ) {
                    sum += rhs._data[k * 2 + r] * lhs[c * 2 + k];
                }

                _data[c * 2 + r] = sum;
            }
        }
    }

    [[nodiscard]] auto operator*( const self& rhs ) const -> self {
        auto tmp{ *this };
        tmp.multiply( rhs );
        return tmp;
    }

    [[nodiscard]] auto determinant() -> value_type {
        //
        return _data[0] * _data[3] - _data[2] * _data[1];
    }

private:
    std::array<value_type, 4> _data;
};

export using matrix2l = matrix2<long long>;
export using matrix2f = matrix2<float>;
export using matrix2d = matrix2<double>;

}  // namespace tire::algebra
