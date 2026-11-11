
module;

#include <charconv>
#include <expected>
#include <filesystem>
#include <fstream>
#include <format>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <vector>

export module mesh : obj;

import : objmesh;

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

const std::map<std::string_view, ObjTokens> tokens = {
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
    const auto begin = str.find_first_not_of( " \t" );

    if ( begin == std::string_view::npos ) {
        return {};
    }

    const auto end = str.find_last_not_of( " \t" );

    return str.substr( begin, ( end - begin ) + 1 );
}

auto splitWhitespace( const std::string_view str ) -> std::vector<std::string_view> {
    auto parts = std::vector<std::string_view>{};

    size_t pos{ 0 };

    while ( pos < str.size() ) {
        const auto start = str.find_first_not_of( " \t", pos );

        if ( start == std::string_view::npos ) {
            break;
        }

        auto end = str.find_first_of( " \t", start );

        if ( end == std::string_view::npos ) {
            end = str.size();
        }

        parts.push_back( str.substr( start, end - start ) );

        pos = end;
    }

    return parts;
}

auto splitSlashes( const std::string_view str ) -> std::vector<std::string_view> {
    auto parts = std::vector<std::string_view>{};

    size_t start{ 0 };

    while ( start <= str.size() ) {
        auto end = str.find( '/', start );

        if ( end == std::string_view::npos ) {
            end = str.size();
        }

        parts.push_back( str.substr( start, end - start ) );

        start = end + 1;
    }

    return parts;
}

auto parseFloat( const std::string_view token ) -> std::expected<float, std::string> {
    auto value = 0.0f;
    const auto result = std::from_chars( token.data(), token.data() + token.size(), value );

    if ( result.ec != std::errc{} || result.ptr != token.data() + token.size() ) {
        return std::unexpected( std::format( "mesh: malformed number: {}", token ) );
    }

    return value;
}

auto parseIndex( const std::string_view token ) -> std::expected<int, std::string> {
    auto value = 0;
    const auto result = std::from_chars( token.data(), token.data() + token.size(), value );

    if ( result.ec != std::errc{} || result.ptr != token.data() + token.size() ) {
        return std::unexpected( std::format( "mesh: malformed index: {}", token ) );
    }

    if ( value <= 0 ) {
        return std::unexpected( std::format( "mesh: invalid index: {}", value ) );
    }

    return value - 1;
}

auto parseFaceCorner( const std::string_view corner ) -> std::expected<std::tuple<int, int, int>, std::string> {
    const auto parts = splitSlashes( corner );

    if ( parts.size() > 3 ) {
        return std::unexpected( std::format( "mesh: malformed face corner: {}", corner ) );
    }

    if ( parts[0].empty() ) {
        return std::unexpected( std::format( "mesh: malformed face corner: {}", corner ) );
    }

    const auto vertexIndex = parseIndex( parts[0] );

    if ( !vertexIndex.has_value() ) {
        return std::unexpected( vertexIndex.error() );
    }

    auto texCoordIndex = -1;
    auto normalIndex = -1;

    if ( parts.size() >= 2 && !parts[1].empty() ) {
        const auto texCoordIndexResult = parseIndex( parts[1] );

        if ( !texCoordIndexResult.has_value() ) {
            return std::unexpected( texCoordIndexResult.error() );
        }

        texCoordIndex = texCoordIndexResult.value();
    }

    if ( parts.size() == 3 && !parts[2].empty() ) {
        const auto normalIndexResult = parseIndex( parts[2] );

        if ( !normalIndexResult.has_value() ) {
            return std::unexpected( normalIndexResult.error() );
        }

        normalIndex = normalIndexResult.value();
    }

    return std::make_tuple( vertexIndex.value(), texCoordIndex, normalIndex );
}

auto parseTriangle( const std::string_view payload ) -> std::expected<ObjFileTriangleIndices, std::string> {
    const auto corners = splitWhitespace( payload );

    if ( corners.size() != 3 ) {
        return std::unexpected( std::format( "mesh: not a triangle face: {}", payload ) );
    }

    auto triangle = ObjFileTriangleIndices{};

    for ( size_t corner = 0; corner < 3; ++corner ) {
        const auto parsed = parseFaceCorner( corners[corner] );

        if ( !parsed.has_value() ) {
            return std::unexpected( parsed.error() );
        }

        const auto [vertexIndex, texCoordIndex, normalIndex] = parsed.value();

        triangle.vertexIndex[corner] = vertexIndex;
        triangle.texCoordIndex[corner] = texCoordIndex;
        triangle.normalIndex[corner] = normalIndex;
    }

    return triangle;
}

export [[nodiscard]] auto readWavefrontObjFile( const std::string& filePath )
    -> std::expected<std::shared_ptr<OBJMesh>, std::string> {
    auto ec = std::error_code{};

    if ( !std::filesystem::exists( filePath, ec ) ) {
        return std::unexpected( std::format( "mesh: file does not exist: {}", filePath ) );
    }

    auto file = std::ifstream{ filePath };

    if ( !file.is_open() ) {
        return std::unexpected( std::format( "mesh: cannot open file: {}", filePath ) );
    }

    auto name = std::string{};
    auto vertices = std::vector<float>{};
    auto vnormals = std::vector<float>{};
    auto txcoords = std::vector<float>{};
    auto triangles = std::vector<ObjFileTriangleIndices>{};

    auto line = std::string{};

    while ( std::getline( file, line ) ) {
        if ( !line.empty() && line.back() == '\r' ) {
            line.pop_back();
        }

        const auto trimmed = trim( line );

        if ( trimmed.empty() ) {
            continue;
        }

        const auto separator = trimmed.find_first_of( " \t" );
        const auto keyword = trimmed.substr( 0, separator );

        auto payload = std::string_view{};

        if ( separator != std::string_view::npos ) {
            payload = trim( trimmed.substr( separator + 1 ) );
        }

        const auto token = tokens.find( keyword );

        if ( token == tokens.end() ) {
            continue;
        }

        switch ( token->second ) {
            case ObjTokens::COMMENT: {
                continue;
            }

            case ObjTokens::OBJECT_NAME: {
                name = std::string{ payload };
                break;
            }

            case ObjTokens::GEOMETRIC_VERTICES: {
                const auto components = splitWhitespace( payload );

                if ( components.size() < 3 ) {
                    return std::unexpected( std::format( "mesh: malformed vertex: {}", payload ) );
                }

                const auto x = parseFloat( components[0] );

                if ( !x.has_value() ) {
                    return std::unexpected( x.error() );
                }

                const auto y = parseFloat( components[1] );

                if ( !y.has_value() ) {
                    return std::unexpected( y.error() );
                }

                const auto z = parseFloat( components[2] );

                if ( !z.has_value() ) {
                    return std::unexpected( z.error() );
                }

                vertices.push_back( x.value() );
                vertices.push_back( y.value() );
                vertices.push_back( z.value() );
                break;
            }

            case ObjTokens::VERTEX_NORMALS: {
                const auto components = splitWhitespace( payload );

                if ( components.size() < 3 ) {
                    return std::unexpected( std::format( "mesh: malformed normal: {}", payload ) );
                }

                const auto x = parseFloat( components[0] );

                if ( !x.has_value() ) {
                    return std::unexpected( x.error() );
                }

                const auto y = parseFloat( components[1] );

                if ( !y.has_value() ) {
                    return std::unexpected( y.error() );
                }

                const auto z = parseFloat( components[2] );

                if ( !z.has_value() ) {
                    return std::unexpected( z.error() );
                }

                vnormals.push_back( x.value() );
                vnormals.push_back( y.value() );
                vnormals.push_back( z.value() );
                break;
            }

            case ObjTokens::TEXTURE_VERTICES: {
                const auto components = splitWhitespace( payload );

                if ( components.size() < 2 ) {
                    return std::unexpected( std::format( "mesh: malformed texcoord: {}", payload ) );
                }

                const auto x = parseFloat( components[0] );

                if ( !x.has_value() ) {
                    return std::unexpected( x.error() );
                }

                const auto y = parseFloat( components[1] );

                if ( !y.has_value() ) {
                    return std::unexpected( y.error() );
                }

                txcoords.push_back( x.value() );
                txcoords.push_back( y.value() );
                break;
            }

            case ObjTokens::FACE: {
                const auto parsed = parseTriangle( payload );

                if ( !parsed.has_value() ) {
                    return std::unexpected( parsed.error() );
                }

                triangles.push_back( parsed.value() );
                break;
            }

            default: {
                break;
            }
        }
    }

    const auto vertexCount = vertices.size() / 3;
    const auto normalCount = vnormals.size() / 3;
    const auto texCoordCount = txcoords.size() / 2;

    for ( const auto& triangle : triangles ) {
        for ( size_t corner = 0; corner < 3; ++corner ) {
            const auto vertexIndex = triangle.vertexIndex[corner];

            if ( vertexIndex < 0 || static_cast<size_t>( vertexIndex ) >= vertexCount ) {
                return std::unexpected(
                    std::format( "mesh: vertex index {} out of range: {} vertices", vertexIndex, vertexCount ) );
            }

            const auto normalIndex = triangle.normalIndex[corner];

            if ( normalIndex != -1 && static_cast<size_t>( normalIndex ) >= normalCount ) {
                return std::unexpected(
                    std::format( "mesh: normal index {} out of range: {} normals", normalIndex, normalCount ) );
            }

            const auto texCoordIndex = triangle.texCoordIndex[corner];

            if ( texCoordIndex != -1 && static_cast<size_t>( texCoordIndex ) >= texCoordCount ) {
                return std::unexpected(
                    std::format( "mesh: texcoord index {} out of range: {} texcoords", texCoordIndex, texCoordCount ) );
            }
        }
    }

    return std::make_shared<OBJMesh>( name, std::move( vertices ), std::move( vnormals ), std::move( txcoords ),
                                      std::move( triangles ) );
}

}  // namespace tire
