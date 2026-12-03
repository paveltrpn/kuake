// Portions of this code belongs to GML linear algebra library by Markus Ilmola.
// Distributed under the Boost Software License, Version 1.0.

module;

export module algebra : spline;

import : concepts;
import : vector2;

namespace tire::algebra {

namespace detail {

template <typename V>
requires Numerical<typename V::value_type> auto bezierImpl( const V* p, int n, typename V::value_type t1,
                                                            typename V::value_type t2, int stride = 1 ) -> V {
    using T = typename V::value_type;

    if ( n == 1 ) {
        return *p;
    }
    if ( n == 2 ) {
        return t1 * p[0] + t2 * p[stride];
    }
    return t1 * bezierImpl( p, n - 1, t1, t2, stride ) + t2 * bezierImpl( p + stride, n - 1, t1, t2, stride );
}

}  // namespace detail

/**
 * Evaluates a bezier curve with D control points at t.
 * @tparam D The number of control points.
 * @param p Control points.
 * @param t Interpolation value [0-1].
 */
export template <int D, typename V>
requires Positive<D>&& Numerical<typename V::value_type> auto bezier( const V ( &p )[D],
                                                                      typename V::value_type t ) -> V {
    using T = typename V::value_type;

    return detail::bezierImpl( &p[0], D, static_cast<T>( 1 ) - t, t );
}

/**
 * Evaluates a bezier surface with D0 X D1 control points at t.
 * @tparam D0 The number of control points along t[0] direction.
 * @tparam D1 The number of control points along t[1] direction.
 * @param p Control points.
 * @param t Interpolation value [0-1].
 */
export template <int D0, int D1, typename V>
requires Positive<D0>&& Positive<D1>&& Numerical<typename V::value_type> auto bezier2(
    const V ( &p )[D1][D0], const vector2<typename V::value_type>& t ) -> V {
    V temp[D1];
    for ( int i = 0; i < D1; ++i ) {
        temp[i] = bezier( p[i], t[0] );
    }
    return bezier( temp, t[1] );
}

namespace detail {

template <int O, int D, typename V>
    requires( O >= 0 ) && Positive<D>&& Numerical<typename V::value_type> auto bezierDerivativeImpl(
        const V ( &p )[D], typename V::value_type t ) -> V {
    using T = typename V::value_type;

    if constexpr ( O == 0 ) {
        return bezier( p, t );
    } else if constexpr ( D == 1 ) {
        return V{};
    } else {
        V temp[D - 1];
        for ( int i = 0; i < D - 1; ++i ) {
            temp[i] = static_cast<T>( D - 1 ) * ( p[i + 1] - p[i] );
        }

        return bezierDerivativeImpl<O - 1>( temp, t );
    }
}

}  // namespace detail

/**
 * Evaluates Oth order derivative of a bezier curve with D control points at t.
 * In the case of O=1 the derivative is tangential to the curve at t.
 * @tparam O The order of the derivative. 1 for the first order.
 * @tparam D The number of control points.
 * @param p Control points.
 * @param t Interpolation value [0-1].
 */
export template <int O, int D, typename V>
requires Positive<O>&& Positive<D>&& Numerical<typename V::value_type> auto bezierDerivative( const V ( &p )[D],
                                                                                              typename V::value_type t )
    -> V {
    return detail::bezierDerivativeImpl<O>( p, t );
}

}  // namespace tire::algebra
