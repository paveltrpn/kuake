
module;

#include <concepts>
#include <type_traits>

export module algebra : concepts;

namespace tire::algebra {

export template <typename T>
concept Numerical = std::integral<T> || std::floating_point<T>;

export template <typename T>
concept SignedIntegral = std::integral<T>&& std::signed_integral<T>;

export template <typename T>
concept UnsignedIntegral = std::integral<T>&& std::unsigned_integral<T>;

export template <auto N>
concept Positive = ( N > 0 );

export template <typename T>
requires Numerical<T> struct matrix2;

export template <typename T>
requires Numerical<T> struct matrix3;

export template <Numerical T>
struct matrix4;

export template <typename T>
requires Numerical<T> struct vector2;

export template <typename T>
requires Numerical<T> struct vector3;

export template <typename T>
requires Numerical<T> struct vector4;

export template <typename T>
concept IsVector = std::is_same_v<T, vector2<typename T::value_type>> ||
                   std::is_same_v<T, vector3<typename T::value_type>> ||
                   std::is_same_v<T, vector4<typename T::value_type>>;

export template <typename T>
concept MatrixFloat =
    std::is_same_v<T, matrix2<float>> || std::is_same_v<T, matrix3<float>> || std::is_same_v<T, matrix4<float>>;

export template <typename T>
concept MatrixDouble =
    std::is_same_v<T, matrix2<double>> || std::is_same_v<T, matrix3<double>> || std::is_same_v<T, matrix4<double>>;

export template <typename T>
concept VectorFloat =
    std::is_same_v<T, vector2<float>> || std::is_same_v<T, vector3<float>> || std::is_same_v<T, vector4<float>>;

export template <typename T>
concept VectorDouble =
    std::is_same_v<T, vector2<double>> || std::is_same_v<T, vector3<double>> || std::is_same_v<T, vector4<double>>;

export template <typename T>
concept VectorInt =
    std::is_same_v<T, vector2<int>> || std::is_same_v<T, vector3<int>> || std::is_same_v<T, vector4<int>>;

export template <typename T>
concept VectorUInt = std::is_same_v<T, vector2<unsigned int>> || std::is_same_v<T, vector3<unsigned int>> ||
                     std::is_same_v<T, vector4<unsigned int>>;

export template <typename T>
concept VectorLong = std::is_same_v<T, vector2<long long>> || std::is_same_v<T, vector3<long long>> ||
                     std::is_same_v<T, vector4<long long>>;

export template <typename T>
concept ConceptMatrix = std::is_same_v<T, matrix4<long long>> || std::is_same_v<T, algebra::matrix4<float>> ||
                        std::is_same_v<T, matrix4<double>> || std::is_same_v<T, algebra::matrix4<int>> ||
                        std::is_same_v<T, matrix4<unsigned int>> || std::is_same_v<T, algebra::matrix3<long long>> ||
                        std::is_same_v<T, matrix3<float>> || std::is_same_v<T, algebra::matrix3<double>> ||
                        std::is_same_v<T, matrix3<int>> || std::is_same_v<T, algebra::matrix3<unsigned int>> ||
                        std::is_same_v<T, matrix2<long long>> || std::is_same_v<T, algebra::matrix2<float>> ||
                        std::is_same_v<T, matrix2<double>> || std::is_same_v<T, algebra::matrix2<int>> ||
                        std::is_same_v<T, matrix2<unsigned int>>;

}  // namespace tire::algebra
