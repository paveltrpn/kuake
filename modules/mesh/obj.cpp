
module;

#include <charconv>
#include <filesystem>
#include <fstream>
#include <format>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <vector>

export module mesh : obj;

import : mesh;

namespace tire {

enum class ObjTokens {
    GEOMETRIC_VERTICES,
    TEXTURE_VERTICES,
    VERTEX_NORMALS,
    PARAMETER_SPACE_VERTICES,
    CURVE_OR_SURFACE,
    DEGREE,
    BASIS_MATRIX,
    STEP_SIZE,
    POINT,
    LINE,
    FACE,
    CURVE,
    CURVE_2D,
    SURFACE,
    PARAMETER_VALUES,
    OUTER_TRIMMING_LOOP,
    INNER_TRIMMING_LOOP,
    SPECIAL_CURVE,
    SPECIAL_POINT,
    END_STATEMENT,
    CONNECT,
    GROUP_NAME,
    SMOOTHING_GROUP,
    MERGING_GROUP,
    OBJECT_NAME,
    BEVEL_INTERPOLATION,
    COLOR_INTERPOLATION,
    DISSOLVE_INTERPOLATION,
    LEVEL_OF_DETAIL,
    MATERIAL_NAME,
    MATERIAL_LIBRARY,
    SHADOW_CASTING,
    RAY_TRACING,
    CURVE_APPROXIMATION_TECHNIQUE,
    SURFACE_APPROXIMATION_TECHNIQUE,
    COMMENT,
};

const std::map<std::string_view, ObjTokens> tokens{
    { "v", ObjTokens::GEOMETRIC_VERTICES },
    { "vt", ObjTokens::TEXTURE_VERTICES },
    { "vn", ObjTokens::VERTEX_NORMALS },
    { "vp", ObjTokens::PARAMETER_SPACE_VERTICES },
    { "cstype", ObjTokens::CURVE_OR_SURFACE },
    { "deg", ObjTokens::DEGREE },
    { "bmat", ObjTokens::BASIS_MATRIX },
    { "step", ObjTokens::STEP_SIZE },
    { "p", ObjTokens::POINT },
    { "l", ObjTokens::LINE },
    { "f", ObjTokens::FACE },
    { "curv", ObjTokens::CURVE },
    { "curv2", ObjTokens::CURVE_2D },
    { "surf", ObjTokens::SURFACE },
    { "parm", ObjTokens::PARAMETER_VALUES },
    { "trim", ObjTokens::OUTER_TRIMMING_LOOP },
    { "hole", ObjTokens::INNER_TRIMMING_LOOP },
    { "scrv", ObjTokens::SPECIAL_CURVE },
    { "sp", ObjTokens::SPECIAL_POINT },
    { "end", ObjTokens::END_STATEMENT },
    { "con", ObjTokens::CONNECT },
    { "g", ObjTokens::GROUP_NAME },
    { "s", ObjTokens::SMOOTHING_GROUP },
    { "mg", ObjTokens::MERGING_GROUP },
    { "o", ObjTokens::OBJECT_NAME },
    { "bevel", ObjTokens::BEVEL_INTERPOLATION },
    { "c_interp", ObjTokens::COLOR_INTERPOLATION },
    { "d_interp", ObjTokens::DISSOLVE_INTERPOLATION },
    { "lod", ObjTokens::LEVEL_OF_DETAIL },
    { "usemtl", ObjTokens::MATERIAL_NAME },
    { "mtllib", ObjTokens::MATERIAL_LIBRARY },
    { "shadow_obj", ObjTokens::SHADOW_CASTING },
    { "trace_obj", ObjTokens::RAY_TRACING },
    { "ctech", ObjTokens::CURVE_APPROXIMATION_TECHNIQUE },
    { "stech", ObjTokens::SURFACE_APPROXIMATION_TECHNIQUE },
    { "#", ObjTokens::COMMENT },
};

auto trim( const std::string_view str ) -> std::string_view {
    const auto begin{ str.find_first_not_of( " \t" ) };

    if ( begin == std::string_view::npos ) {
        return {};
    }

    const auto end{ str.find_last_not_of( " \t" ) };

    return str.substr( begin, ( end - begin ) + 1 );
}

auto splitWhitespace( const std::string_view str ) -> std::vector<std::string_view> {
    auto parts{ std::vector<std::string_view>{} };

    size_t pos{ 0 };

    while ( pos < str.size() ) {
        const auto start{ str.find_first_not_of( " \t", pos ) };

        if ( start == std::string_view::npos ) {
            break;
        }

        auto end{ str.find_first_of( " \t", start ) };

        if ( end == std::string_view::npos ) {
            end = str.size();
        }

        parts.push_back( str.substr( start, end - start ) );

        pos = end;
    }

    return parts;
}

auto splitSlashes( const std::string_view str ) -> std::vector<std::string_view> {
    auto parts{ std::vector<std::string_view>{} };

    size_t start{ 0 };

    while ( start <= str.size() ) {
        auto end{ str.find( '/', start ) };

        if ( end == std::string_view::npos ) {
            end = str.size();
        }

        parts.push_back( str.substr( start, end - start ) );

        start = end + 1;
    }

    return parts;
}

auto parseFloat( const std::string_view token ) -> float {
    auto value{ 0.0f };
    const auto result{ std::from_chars( token.data(), token.data() + token.size(), value ) };

    if ( result.ec != std::errc{} || result.ptr != token.data() + token.size() ) {
        throw std::runtime_error( std::format( "mesh: malformed number: {}", token ) );
    }

    return value;
}

auto parseIndex( const std::string_view token ) -> int {
    auto value{ 0 };
    const auto result{ std::from_chars( token.data(), token.data() + token.size(), value ) };

    if ( result.ec != std::errc{} || result.ptr != token.data() + token.size() ) {
        throw std::runtime_error( std::format( "mesh: malformed index: {}", token ) );
    }

    if ( value <= 0 ) {
        throw std::runtime_error( std::format( "mesh: invalid index: {}", value ) );
    }

    return value - 1;
}

auto parseFaceCorner( const std::string_view corner ) -> std::tuple<int, int, int> {
    const auto parts{ splitSlashes( corner ) };

    if ( parts.size() > 3 ) {
        throw std::runtime_error( std::format( "mesh: malformed face corner: {}", corner ) );
    }

    if ( parts[ 0 ].empty() ) {
        throw std::runtime_error( std::format( "mesh: malformed face corner: {}", corner ) );
    }

    auto vertexIndex{ parseIndex( parts[ 0 ] ) };
    auto texCoordIndex{ -1 };
    auto normalIndex{ -1 };

    if ( parts.size() >= 2 && !parts[ 1 ].empty() ) {
        texCoordIndex = parseIndex( parts[ 1 ] );
    }

    if ( parts.size() == 3 && !parts[ 2 ].empty() ) {
        normalIndex = parseIndex( parts[ 2 ] );
    }

    return { vertexIndex, texCoordIndex, normalIndex };
}

auto parseTriangle( const std::string_view payload ) -> ObjFileTriangleIndices {
    const auto corners{ splitWhitespace( payload ) };

    if ( corners.size() != 3 ) {
        throw std::runtime_error( std::format( "mesh: not a triangle face: {}", payload ) );
    }

    auto triangle{ ObjFileTriangleIndices{} };

    for ( size_t corner{ 0 }; corner < 3; ++corner ) {
        const auto [ vertexIndex, texCoordIndex, normalIndex ] = parseFaceCorner( corners[ corner ] );

        triangle.vertexIndex[ corner ] = vertexIndex;
        triangle.texCoordIndex[ corner ] = texCoordIndex;
        triangle.normalIndex[ corner ] = normalIndex;
    }

    return triangle;
}

export [[nodiscard]] auto readWavefrontObjFile( const std::string& filePath ) -> std::shared_ptr<OBJMesh> {
    auto ec{ std::error_code{} };

    if ( !std::filesystem::exists( filePath, ec ) ) {
        throw std::runtime_error( std::format( "mesh: file does not exist: {}", filePath ) );
    }

    auto file{ std::ifstream{ filePath } };

    if ( !file.is_open() ) {
        throw std::runtime_error( std::format( "mesh: cannot open file: {}", filePath ) );
    }

    auto name{ std::string{} };
    auto vertices{ std::vector<float>{} };
    auto vnormals{ std::vector<float>{} };
    auto txcoords{ std::vector<float>{} };
    auto triangles{ std::vector<ObjFileTriangleIndices>{} };

    auto line{ std::string{} };

    while ( std::getline( file, line ) ) {
        if ( !line.empty() && line.back() == '\r' ) {
            line.pop_back();
        }

        const auto trimmed{ trim( line ) };

        if ( trimmed.empty() ) {
            continue;
        }

        const auto separator{ trimmed.find_first_of( " \t" ) };
        const auto keyword{ trimmed.substr( 0, separator ) };

        auto payload{ std::string_view{} };

        if ( separator != std::string_view::npos ) {
            payload = trim( trimmed.substr( separator + 1 ) );
        }

        const auto token{ tokens.find( keyword ) };

        if ( token == tokens.end() ) {
            continue;
        }

        if ( token->second == ObjTokens::COMMENT ) {
            continue;
        } else if ( token->second == ObjTokens::OBJECT_NAME ) {
            name = std::string{ payload };
        } else if ( token->second == ObjTokens::GEOMETRIC_VERTICES ) {
            const auto components{ splitWhitespace( payload ) };

            if ( components.size() < 3 ) {
                throw std::runtime_error( std::format( "mesh: malformed vertex: {}", payload ) );
            }

            vertices.push_back( parseFloat( components[ 0 ] ) );
            vertices.push_back( parseFloat( components[ 1 ] ) );
            vertices.push_back( parseFloat( components[ 2 ] ) );
        } else if ( token->second == ObjTokens::VERTEX_NORMALS ) {
            const auto components{ splitWhitespace( payload ) };

            if ( components.size() < 3 ) {
                throw std::runtime_error( std::format( "mesh: malformed normal: {}", payload ) );
            }

            vnormals.push_back( parseFloat( components[ 0 ] ) );
            vnormals.push_back( parseFloat( components[ 1 ] ) );
            vnormals.push_back( parseFloat( components[ 2 ] ) );
        } else if ( token->second == ObjTokens::TEXTURE_VERTICES ) {
            const auto components{ splitWhitespace( payload ) };

            if ( components.size() < 2 ) {
                throw std::runtime_error( std::format( "mesh: malformed texcoord: {}", payload ) );
            }

            txcoords.push_back( parseFloat( components[ 0 ] ) );
            txcoords.push_back( parseFloat( components[ 1 ] ) );
        } else if ( token->second == ObjTokens::FACE ) {
            triangles.push_back( parseTriangle( payload ) );
        }
    }

    const auto vertexCount{ vertices.size() / 3 };
    const auto normalCount{ vnormals.size() / 3 };
    const auto texCoordCount{ txcoords.size() / 2 };

    for ( const auto& triangle : triangles ) {
        for ( size_t corner{ 0 }; corner < 3; ++corner ) {
            const auto vertexIndex{ triangle.vertexIndex[ corner ] };

            if ( vertexIndex < 0 || static_cast<size_t>( vertexIndex ) >= vertexCount ) {
                throw std::runtime_error(
                    std::format( "mesh: vertex index {} out of range: {} vertices", vertexIndex, vertexCount ) );
            }

            const auto normalIndex{ triangle.normalIndex[ corner ] };

            if ( normalIndex != -1 && static_cast<size_t>( normalIndex ) >= normalCount ) {
                throw std::runtime_error(
                    std::format( "mesh: normal index {} out of range: {} normals", normalIndex, normalCount ) );
            }

            const auto texCoordIndex{ triangle.texCoordIndex[ corner ] };

            if ( texCoordIndex != -1 && static_cast<size_t>( texCoordIndex ) >= texCoordCount ) {
                throw std::runtime_error( std::format( "mesh: texcoord index {} out of range: {} texcoords",
                                                       texCoordIndex, texCoordCount ) );
            }
        }
    }

    return std::make_shared<OBJMesh>( name, std::move( vertices ), std::move( vnormals ), std::move( txcoords ),
                                      std::move( triangles ) );
}

}  // namespace tire
