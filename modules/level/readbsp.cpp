module;

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <format>
#include <print>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

export module level : readbsp;

import : bspfile;

namespace tire {

enum class BspParseError {
    Success = 0,
    DataTooSmall,
    BadVersion,
    TruncatedData,
    BadLumpSize,
    BadReference
};

/* Vertex of an expanded face, position is transformed to GL orientation and
   texture coordinates are mapped from the raw quake position */
export struct BspVertex {
    std::array<float, 3> _position{};
    std::array<float, 2> _texCoord{};
    std::array<float, 3> _normal{};
};

/* Expanded face geometry, index aligned with the parsed DsFace array, faces
   that are skipped keep an empty vertex list */
export struct BspFace {
    std::vector<BspVertex> _vertices{};
    int32_t _texInfo{};
};

/* Raw palettized texture, only the level 0 mip bytes are kept */
export struct BspTexture {
    std::array<char, 16> _name{};
    uint32_t _width{};
    uint32_t _height{};
    std::vector<std::byte> _pixels{};
};

// ============================================================================
// ============== Bsp =========================================================
// ============================================================================

// Parser over quake bsp byte data in the id tech 1 format, every lump read is
// bounds-checked against the file and returns std::expected with a
// BspParseError code on failure. Texture data stays raw with level 0 mip bytes
// only, no palette conversion is performed. Reads use std::memcpy with a
// little-endian host assumption.
export struct Bsp final {
public:
    Bsp() = delete;

    Bsp( std::vector<std::byte> bspData )
        : _bspData{ std::move( bspData ) } {
        //
        const auto parsed = parse();

        if ( !parsed.has_value() ) {
            throw std::runtime_error( getErrorMessage( parsed.error(), _bspHeader._version ) );
        }
    }

    Bsp( const Bsp& other ) = default;
    Bsp( Bsp&& other ) = default;

    auto operator=( const Bsp& other ) -> Bsp& = default;
    auto operator=( Bsp&& other ) -> Bsp& = default;

    ~Bsp() = default;

    [[nodiscard]] auto header() const -> DHeader {
        //
        return _bspHeader;
    }

    [[nodiscard]] auto planes() const -> std::vector<DPlane> {
        //
        return _planes;
    }

    [[nodiscard]] auto vertices() const -> std::vector<DVertex> {
        //
        return _vertices;
    }

    [[nodiscard]] auto texInfo() const -> std::vector<TexInfo> {
        //
        return _texInfo;
    }

    [[nodiscard]] auto faces() const -> std::vector<DsFace> {
        //
        return _faces;
    }

    [[nodiscard]] auto edges() const -> std::vector<DsEdge> {
        //
        return _edges;
    }

    [[nodiscard]] auto surfEdges() const -> std::vector<int32_t> {
        //
        return _surfEdges;
    }

    [[nodiscard]] auto textures() const -> std::vector<BspTexture> {
        //
        return _textures;
    }

    [[nodiscard]] auto faceGeometry() const -> std::vector<BspFace> {
        //
        return _faceGeometry;
    }

private:
    // Reads a whole lump of fixed size elements, bounds are checked with
    // overflow protection and the size must be divisible by the element size.
    template <typename T>
    auto readLump( const DEntry& entry ) -> std::expected<std::vector<T>, BspParseError> {
        if ( ( entry._offset < 0 ) || ( entry._size < 0 ) ) {
            return std::unexpected( BspParseError::TruncatedData );
        }

        const auto offset = static_cast<size_t>( entry._offset );
        const auto size = static_cast<size_t>( entry._size );

        if ( ( offset > _bspData.size() ) || ( size > _bspData.size() - offset ) ) {
            return std::unexpected( BspParseError::TruncatedData );
        }

        if ( ( size % sizeof( T ) ) != 0 ) {
            return std::unexpected( BspParseError::BadLumpSize );
        }

        auto elements = std::vector<T>{};
        elements.resize( size / sizeof( T ) );

        if ( size > 0 ) {
            std::memcpy( elements.data(), _bspData.data() + offset, size );
        }

        return elements;
    }

    // Parses the miptex lump, texture offsets are relative to the lump start
    // and slots with a -1 offset keep an empty entry so miptex indexing stays
    // valid.
    auto readTextures() -> std::expected<void, BspParseError> {
        const auto& lump = _bspHeader._miptex;

        if ( ( lump._offset < 0 ) || ( lump._size < 0 ) ) {
            return std::unexpected( BspParseError::TruncatedData );
        }

        const auto lumpOffset = static_cast<size_t>( lump._offset );
        const auto lumpSize = static_cast<size_t>( lump._size );

        if ( ( lumpOffset > _bspData.size() ) || ( lumpSize > _bspData.size() - lumpOffset ) ) {
            return std::unexpected( BspParseError::TruncatedData );
        }

        if ( lumpSize < sizeof( int32_t ) ) {
            return std::unexpected( BspParseError::TruncatedData );
        }

        auto count{ int32_t{} };
        std::memcpy( &count, _bspData.data() + lumpOffset, sizeof( count ) );

        if ( ( count < 0 ) || ( count > d_maxMapTextures ) ) {
            return std::unexpected( BspParseError::BadReference );
        }

        const auto offsetsSize = static_cast<size_t>( count ) * sizeof( int32_t );

        if ( ( sizeof( int32_t ) + offsetsSize ) > lumpSize ) {
            return std::unexpected( BspParseError::TruncatedData );
        }

        auto textures = std::vector<BspTexture>{};
        textures.resize( static_cast<size_t>( count ) );

        for ( size_t i{ 0 }; i < textures.size(); ++i ) {
            const auto directoryOffset = lumpOffset + sizeof( int32_t ) + ( i * sizeof( int32_t ) );

            auto slotOffset{ int32_t{} };
            std::memcpy( &slotOffset, _bspData.data() + directoryOffset, sizeof( slotOffset ) );

            // Slot offset -1 marks a missing texture, the slot keeps an empty
            // entry so miptex indexing stays valid.
            if ( slotOffset == -1 ) {
                continue;
            }

            const auto miptexOffset = lumpOffset + static_cast<size_t>( slotOffset );

            if ( ( miptexOffset > _bspData.size() ) || ( sizeof( Miptex ) > _bspData.size() - miptexOffset ) ) {
                return std::unexpected( BspParseError::TruncatedData );
            }

            auto miptex = Miptex{};
            std::memcpy( &miptex, _bspData.data() + miptexOffset, sizeof( miptex ) );

            const auto pixelsOffset = miptexOffset + static_cast<size_t>( miptex._offsets[0] );
            const auto pixelCount = static_cast<size_t>( miptex._width ) * static_cast<size_t>( miptex._height );

            if ( ( pixelsOffset > _bspData.size() ) || ( pixelCount > _bspData.size() - pixelsOffset ) ) {
                return std::unexpected( BspParseError::TruncatedData );
            }

            auto& texture = textures[i];
            texture._name = miptex._name;
            texture._width = miptex._width;
            texture._height = miptex._height;
            texture._pixels.resize( pixelCount );

            if ( pixelCount > 0 ) {
                std::memcpy( texture._pixels.data(), _bspData.data() + pixelsOffset, pixelCount );
            }
        }

        _textures = std::move( textures );

        return {};
    }

    // Expands every DsFace into render ready vertices, positions are
    // transformed from quake to GL orientation and normals come from the face
    // plane, the _side field is ignored. Reference validation is all or
    // nothing, one out of range index fails the whole parse.
    auto buildFaceGeometry() -> std::expected<void, BspParseError> {
        auto geometry = std::vector<BspFace>{};
        geometry.reserve( _faces.size() );

        for ( size_t i{ 0 }; i < _faces.size(); ++i ) {
            const auto& bspFace = _faces[i];

            if ( ( bspFace._planeNum < 0 ) || ( static_cast<size_t>( bspFace._planeNum ) >= _planes.size() ) ) {
                return std::unexpected( BspParseError::BadReference );
            }

            if ( ( bspFace._texInfo < 0 ) || ( static_cast<size_t>( bspFace._texInfo ) >= _texInfo.size() ) ) {
                return std::unexpected( BspParseError::BadReference );
            }

            if ( ( bspFace._firstEdge < 0 ) || ( bspFace._numEdges < 0 ) ) {
                return std::unexpected( BspParseError::BadReference );
            }

            const auto firstEdge = static_cast<size_t>( bspFace._firstEdge );
            const auto numEdges = static_cast<size_t>( bspFace._numEdges );

            if ( ( firstEdge > _surfEdges.size() ) || ( numEdges > _surfEdges.size() - firstEdge ) ) {
                return std::unexpected( BspParseError::BadReference );
            }

            auto face = BspFace{};
            face._texInfo = bspFace._texInfo;

            const auto& texInfo = _texInfo[static_cast<size_t>( bspFace._texInfo )];
            const auto& plane = _planes[static_cast<size_t>( bspFace._planeNum )];

            // Faces without a texture or with a trigger or clip texture carry
            // no renderable geometry, keep them as empty entries.
            if ( ( texInfo._miptex < 0 ) || ( static_cast<size_t>( texInfo._miptex ) >= _textures.size() ) ) {
                geometry.push_back( std::move( face ) );
                continue;
            }

            const auto& texture = _textures[static_cast<size_t>( texInfo._miptex )];

            // Texture names on disk are not guaranteed to be NUL terminated,
            // bound the name to the first NUL or the full 16 bytes.
            size_t nameLength{ 0 };
            while ( ( nameLength < texture._name.size() ) && ( texture._name[nameLength] != '\0' ) ) {
                ++nameLength;
            }

            const auto textureName = std::string_view{ texture._name.data(), nameLength };

            if ( ( textureName == "trigger" ) || ( textureName == "clip" ) ) {
                geometry.push_back( std::move( face ) );
                continue;
            }

            // Guard zero texture dimensions by substituting a unit divisor.
            auto widthDivisor{ 1.0f };
            auto heightDivisor{ 1.0f };
            if ( texture._width != 0 ) {
                widthDivisor = static_cast<float>( texture._width );
            }
            if ( texture._height != 0 ) {
                heightDivisor = static_cast<float>( texture._height );
            }

            face._vertices.reserve( numEdges );

            for ( size_t j{ 0 }; j < numEdges; ++j ) {
                const auto surfEdge = _surfEdges[firstEdge + j];

                // A negative surfedge marks a counterclockwise edge use, the
                // index is widened to 64 bits so negating the most negative
                // surfedge cannot overflow.
                auto edgeIndex{ int64_t{} };
                if ( surfEdge < 0 ) {
                    edgeIndex = -static_cast<int64_t>( surfEdge );
                } else {
                    edgeIndex = surfEdge;
                }

                if ( static_cast<size_t>( edgeIndex ) >= _edges.size() ) {
                    return std::unexpected( BspParseError::BadReference );
                }

                const auto& edge = _edges[static_cast<size_t>( edgeIndex )];

                auto vertIndex{ size_t{} };
                if ( surfEdge < 0 ) {
                    vertIndex = static_cast<size_t>( edge._v[1] );
                } else {
                    vertIndex = static_cast<size_t>( edge._v[0] );
                }

                if ( vertIndex >= _vertices.size() ) {
                    return std::unexpected( BspParseError::BadReference );
                }

                const auto& position = _vertices[vertIndex]._point;

                auto vertex = BspVertex{};

                // Negate y and flip y and z so the geometry is oriented
                // properly for GL.
                vertex._position[0] = position[0];
                vertex._position[1] = position[2];
                vertex._position[2] = -position[1];

                // Texture coordinates are computed on the raw quake position.
                vertex._texCoord[0] =
                    ( ( position[0] * texInfo._vecs[0][0] ) + ( position[1] * texInfo._vecs[0][1] ) +
                      ( position[2] * texInfo._vecs[0][2] ) + texInfo._vecs[0][3] ) /
                    widthDivisor;
                vertex._texCoord[1] =
                    ( ( position[0] * texInfo._vecs[1][0] ) + ( position[1] * texInfo._vecs[1][1] ) +
                      ( position[2] * texInfo._vecs[1][2] ) + texInfo._vecs[1][3] ) /
                    heightDivisor;

                vertex._normal = plane._normal;

                face._vertices.push_back( std::move( vertex ) );
            }

            geometry.push_back( std::move( face ) );
        }

        _faceGeometry = std::move( geometry );

        return {};
    }

    // Common data blob parse entry: validates the header, reads all geometry
    // lumps and expands the face geometry, propagating the first inner error.
    auto parse() -> std::expected<void, BspParseError> {
        if ( _bspData.size() < sizeof( DHeader ) ) {
            return std::unexpected( BspParseError::DataTooSmall );
        }

        // Little-endian host assumption.
        std::memcpy( &_bspHeader, _bspData.data(), sizeof( _bspHeader ) );

        if ( _bspHeader._version != d_bspVersion ) {
            return std::unexpected( BspParseError::BadVersion );
        }

        const auto planes = readLump<DPlane>( _bspHeader._planes );

        if ( !planes.has_value() ) {
            return std::unexpected( planes.error() );
        }

        _planes = std::move( planes.value() );

        const auto vertices = readLump<DVertex>( _bspHeader._vertices );

        if ( !vertices.has_value() ) {
            return std::unexpected( vertices.error() );
        }

        _vertices = std::move( vertices.value() );

        const auto texInfo = readLump<TexInfo>( _bspHeader._texinfo );

        if ( !texInfo.has_value() ) {
            return std::unexpected( texInfo.error() );
        }

        _texInfo = std::move( texInfo.value() );

        const auto faces = readLump<DsFace>( _bspHeader._faces );

        if ( !faces.has_value() ) {
            return std::unexpected( faces.error() );
        }

        _faces = std::move( faces.value() );

        const auto edges = readLump<DsEdge>( _bspHeader._edges );

        if ( !edges.has_value() ) {
            return std::unexpected( edges.error() );
        }

        _edges = std::move( edges.value() );

        const auto surfEdges = readLump<int32_t>( _bspHeader._ledges );

        if ( !surfEdges.has_value() ) {
            return std::unexpected( surfEdges.error() );
        }

        _surfEdges = std::move( surfEdges.value() );

        const auto textures = readTextures();

        if ( !textures.has_value() ) {
            return std::unexpected( textures.error() );
        }

        const auto geometry = buildFaceGeometry();

        if ( !geometry.has_value() ) {
            return std::unexpected( geometry.error() );
        }

        return {};
    }

private:
    static auto getErrorMessage( BspParseError error, int32_t version ) -> std::string {
        switch ( error ) {
            case BspParseError::DataTooSmall: {
                return std::format( "bsp: data too small: header requires {} bytes", sizeof( DHeader ) );
            }
            case BspParseError::BadVersion: {
                return std::format( "bsp: unsupported version: {}, expected {}", version, d_bspVersion );
            }
            case BspParseError::TruncatedData: {
                return "bsp: truncated data, lump or texture data exceeds file bounds";
            }
            case BspParseError::BadLumpSize: {
                return "bsp: lump size is not a multiple of the element size";
            }
            case BspParseError::BadReference: {
                return "bsp: index reference out of range";
            }
            default: {
                return "bsp: unknown parsing error";
            }
        }
    }

private:
    // NOTE: read related data.
    std::vector<std::byte> _bspData{};

    // NOTE: bsp related data.
    DHeader _bspHeader{};

    std::vector<DPlane> _planes{};
    std::vector<DVertex> _vertices{};
    std::vector<TexInfo> _texInfo{};
    std::vector<DsFace> _faces{};
    std::vector<DsEdge> _edges{};
    std::vector<int32_t> _surfEdges{};
    std::vector<BspTexture> _textures{};
    std::vector<BspFace> _faceGeometry{};
};

}  // namespace tire
