module;

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module bsp : readbsp;

import algebra;
import log;

import : bspfile;
import : entities;

namespace tire {

using namespace algebra;

// Atlas texture width in texels, one texel holds one 16x16 luxel sample.
constexpr auto d_bspAtlasWidth = uint32_t{ 2048 };

// Plain collision data cut of a parsed BSP map: planes, clipnode trees,
// models and the spawn spot found in the parsed entities, built and handed
// out by Bsp.
export struct CollideWorld {
    std::vector<DPlane> _planes{};
    std::vector<DsClipNode> _clipNodes{};
    std::vector<DModel> _models{};
    std::optional<SpawnPointSct> _spawn{};
};

// Vertex of an expanded face, position is transformed to GL orientation and
// texture coordinates are mapped from the raw quake position.
export struct BspVertex {
    vector3f _position{};
    vector2f _texCoord{};
    vector3f _normal{};
};

// Expanded face geometry, index aligned with the parsed DsFace array, faces
// that are skipped keep an empty vertex list.
export struct BspFace {
    std::vector<BspVertex> _vertices{};
    int32_t _texInfo{};
};

// Raw palettized texture, only the level 0 mip bytes are kept.
export struct BspTexture {
    std::array<char, 16> _name{};
    uint32_t _width{};
    uint32_t _height{};
    std::vector<std::byte> _pixels{};
};

// Per-face lightmap block placement inside the shared lightmap atlas, index
// aligned with the expanded face geometry; entries with _lit == false use
// the shared white texel.
export struct BspLightmapBlock {
    bool _lit{ false };

    uint32_t _atlasX{};
    uint32_t _atlasY{};

    uint32_t _smax{};
    uint32_t _tmax{};

    float _minsS{};
    float _minsT{};

    int32_t _lightOffset{};
};

// Lightmap atlas computed from the parsed face geometry, RGBA pixels for
// the lightmap texture upload plus per-face block placement for the vertex
// stream.
export struct BspLightmapAtlas {
    uint32_t _width{};
    uint32_t _height{};
    std::vector<uint8_t> _pixels{};           // RGBA bytes, width * height * 4.
    std::vector<BspLightmapBlock> _blocks{};  // Index aligned with faceGeometry().
};

// ============================================================================
// ============== Bsp =========================================================
// ============================================================================

export struct Bsp final {
public:
    Bsp() = delete;

    Bsp( std::vector<std::byte> bspData )
        : _bspData{ std::move( bspData ) } {
        //
        const auto parsed = parse();

        if ( !parsed.has_value() ) {
            throw std::runtime_error( bspParseErrorMessage( parsed.error(), _bspHeader._version ) );
        }
    }

    Bsp( const Bsp& other ) = default;
    Bsp( Bsp&& other ) = default;

    auto operator=( const Bsp& other ) -> Bsp& = default;
    auto operator=( Bsp&& other ) -> Bsp& = default;

    ~Bsp() = default;

    [[nodiscard]]
    auto header() const -> DHeader {
        //
        return _bspHeader;
    }

    [[nodiscard]]
    auto planes() const -> std::vector<DPlane> {
        //
        return _planes;
    }

    [[nodiscard]]
    auto vertices() const -> std::vector<DVertex> {
        //
        return _vertices;
    }

    [[nodiscard]]
    auto texInfo() const -> std::vector<TexInfo> {
        //
        return _texInfo;
    }

    [[nodiscard]]
    auto faces() const -> std::vector<DsFace> {
        //
        return _faces;
    }

    [[nodiscard]]
    auto edges() const -> std::vector<DsEdge> {
        //
        return _edges;
    }

    [[nodiscard]]
    auto surfEdges() const -> std::vector<int32_t> {
        //
        return _surfEdges;
    }

    [[nodiscard]]
    auto textures() const -> std::vector<BspTexture> {
        //
        return _textures;
    }

    [[nodiscard]]
    auto faceGeometry() const -> std::vector<BspFace> {
        //
        return _faceGeometry;
    }

    [[nodiscard]]
    auto lightData() const -> std::vector<std::byte> {
        //
        return _lightData;
    }

    // Parsed entity blocks of the entities lump, one block per brace block
    // in the text.
    [[nodiscard]]
    auto entities() const -> std::vector<EntityRawData> {
        //
        return _entities;
    }

    // First entity whose "classname" value matches name, nullopt when none
    // matches.
    [[nodiscard]]
    auto classnameGet( std::string_view name ) const -> std::optional<EntityRawData> {
        //
        return findEntity( "classname", name );
    }

    // First entity whose "targetname" value matches name, nullopt when none
    // matches.
    [[nodiscard]]
    auto targetnameGet( std::string_view name ) const -> std::optional<EntityRawData> {
        //
        return findEntity( "targetname", name );
    }

    // Collision data cut of the parsed map: planes, clipnode trees, models
    // and the spawn spot found in the entities, copied out for headless
    // consumers like the server.
    [[nodiscard]]
    auto collideWorld() const -> CollideWorld {
        auto world = CollideWorld{};

        world._planes = _planes;
        world._clipNodes = _clipNodes;
        world._models = _models;
        world._spawn = findSpawnPoint( _entities );

        return world;
    }

    // Computes the lightmap atlas from the parsed face geometry: per-face
    // luxel extents, shelf packing into the fixed width atlas and expansion
    // of the style 0 lightmap samples to RGBA. Faces skipped by the parser,
    // degenerate faces and faces without a lightmap keep an unlit block and
    // sample the shared white texel at atlas (0, 0), which the shelf packer
    // reserves and the pre-fill keeps fullbright.
    [[nodiscard]]
    auto lightmapAtlas() const -> BspLightmapAtlas {
        const auto& faceGeometry = _faceGeometry;
        const auto& bspFaces = _faces;
        const auto& texInfos = _texInfo;
        const auto& textures = _textures;
        const auto& lightData = _lightData;

        // Per-face lightmap block bookkeeping, index aligned with the face
        // arrays; entries with _lit == false use the shared white texel.
        auto blocks = std::vector<BspLightmapBlock>{};
        blocks.resize( faceGeometry.size() );

        // Pass one: compute the raw texcoord extents and the 16-unit grid
        // block dimensions of every lightmapped face, then shelf pack the
        // blocks into the fixed width atlas to obtain positions and the
        // total atlas height.
        auto shelfX = uint32_t{ 1 };
        auto shelfY = uint32_t{ 0 };
        auto shelfHeight = uint32_t{ 1 };

        auto atlasHeight = uint32_t{ 1 };

        for ( size_t i{ 0 }; i < faceGeometry.size(); ++i ) {
            const auto& face = faceGeometry[i];

            // Faces skipped by the parser or degenerate faces carry no
            // geometry and no lightmap.
            if ( face._vertices.size() < 3 ) {
                continue;
            }

            const auto& bspFace = bspFaces[i];

            if ( ( bspFace._lightOffset < 0 ) || ( bspFace._styles[0] == 255 ) ) {
                continue;
            }

            const auto& texInfo = texInfos[static_cast<size_t>( face._texInfo )];

            // Sky and liquid surfaces carry no lightmap by contract, they
            // are drawn fullbright through the shared white texel.
            if ( ( texInfo._flags & d_texSpecial ) != 0 ) {
                continue;
            }

            if ( lightData.empty() ) {
                continue;
            }

            const auto& texture = textures[static_cast<size_t>( texInfo._miptex )];

            // Zero guarded texture dimensions, mirrors the divisor choice
            // of the parser so raw texcoords are recovered exactly.
            auto widthDivisor{ 1.0f };
            auto heightDivisor{ 1.0f };

            if ( texture._width != 0 ) {
                widthDivisor = static_cast<float>( texture._width );
            }

            if ( texture._height != 0 ) {
                heightDivisor = static_cast<float>( texture._height );
            }

            auto minS = std::numeric_limits<float>::max();
            auto maxS = std::numeric_limits<float>::lowest();
            auto minT = std::numeric_limits<float>::max();
            auto maxT = std::numeric_limits<float>::lowest();

            for ( const auto& vertex : face._vertices ) {
                const auto rawS = vertex._texCoord[0] * widthDivisor;
                const auto rawT = vertex._texCoord[1] * heightDivisor;

                minS = std::min( minS, rawS );
                maxS = std::max( maxS, rawS );
                minT = std::min( minT, rawT );
                maxT = std::max( maxT, rawT );
            }

            const auto minLuxelS = static_cast<int64_t>( std::floor( minS / d_bspLuxelSize ) );
            const auto maxLuxelS = static_cast<int64_t>( std::ceil( maxS / d_bspLuxelSize ) );
            const auto minLuxelT = static_cast<int64_t>( std::floor( minT / d_bspLuxelSize ) );
            const auto maxLuxelT = static_cast<int64_t>( std::ceil( maxT / d_bspLuxelSize ) );

            auto& block = blocks[i];
            block._lit = true;
            block._smax = static_cast<uint32_t>( maxLuxelS - minLuxelS + 1 );
            block._tmax = static_cast<uint32_t>( maxLuxelT - minLuxelT + 1 );
            block._minsS = static_cast<float>( minLuxelS ) * d_bspLuxelSize;
            block._minsT = static_cast<float>( minLuxelT ) * d_bspLuxelSize;
            block._lightOffset = bspFace._lightOffset;

            // A block wider than the atlas cannot be placed at all, the map
            // data is broken beyond what this renderer accepts.
            if ( block._smax > d_bspAtlasWidth ) {
                log::fatal( "Bsp face {} lightmap block width {} exceeds atlas width {}", i, block._smax,
                            d_bspAtlasWidth );
            }

            // Shelf packing: roll over to the next shelf row when the block
            // does not fit the remaining shelf width.
            if ( ( shelfX + block._smax ) > d_bspAtlasWidth ) {
                shelfY += shelfHeight;
                shelfHeight = 0;
                shelfX = 0;
            }

            block._atlasX = shelfX;
            block._atlasY = shelfY;

            shelfX += block._smax;

            if ( block._tmax > shelfHeight ) {
                shelfHeight = block._tmax;
            }

            if ( ( shelfY + shelfHeight ) > atlasHeight ) {
                atlasHeight = shelfY + shelfHeight;
            }
        }

        const auto atlasWidth = d_bspAtlasWidth;

        // Atlas pre-fill with full brightness so the shared white texel at
        // (0, 0) and any unpacked texel sample as fullbright.
        const auto atlasTexelCount = static_cast<size_t>( atlasWidth ) * static_cast<size_t>( atlasHeight );

        auto atlasPixels = std::vector<uint8_t>{};
        atlasPixels.resize( atlasTexelCount * 4, 255 );

        // Pass two: copy the style 0 lightmap samples of every lit face into
        // its atlas block, expanding the single byte brightness samples to
        // RGBA with r = g = b = sample and full alpha.
        for ( size_t i{ 0 }; i < faceGeometry.size(); ++i ) {
            const auto& block = blocks[i];

            if ( !block._lit ) {
                continue;
            }

            const auto sampleCount = static_cast<int64_t>( block._smax ) * static_cast<int64_t>( block._tmax );
            const auto sampleEnd = static_cast<int64_t>( block._lightOffset ) + sampleCount;

            if ( sampleEnd > static_cast<int64_t>( lightData.size() ) ) {
                log::fatal( "Bsp face {} lightmap block of {} bytes at offset {} exceeds the lighting lump size {}", i,
                            sampleCount, block._lightOffset, lightData.size() );
            }

            for ( size_t row{ 0 }; row < block._tmax; ++row ) {
                const auto srcBase = static_cast<size_t>( block._lightOffset ) + row * block._smax;
                const auto dstBase =
                    ( ( static_cast<size_t>( block._atlasY ) + row ) * static_cast<size_t>( atlasWidth ) +
                      static_cast<size_t>( block._atlasX ) ) *
                    4;

                for ( size_t col{ 0 }; col < block._smax; ++col ) {
                    const auto sample = std::to_integer<uint8_t>( lightData[srcBase + col] );

                    atlasPixels[dstBase + col * 4 + 0] = sample;
                    atlasPixels[dstBase + col * 4 + 1] = sample;
                    atlasPixels[dstBase + col * 4 + 2] = sample;
                }
            }
        }

        auto atlas = BspLightmapAtlas{};
        atlas._width = atlasWidth;
        atlas._height = atlasHeight;
        atlas._pixels = std::move( atlasPixels );
        atlas._blocks = std::move( blocks );

        return atlas;
    }

private:
    // First entity whose value for key matches name, nullopt when none
    // matches or the key is absent.
    [[nodiscard]]
    auto findEntity( std::string_view key, std::string_view name ) const -> std::optional<EntityRawData> {
        for ( const auto& entity : _entities ) {
            if ( entity.getValue( key ) == name ) {
                return entity;
            }
        }

        return std::nullopt;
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

        auto count = int32_t{};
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

            auto slotOffset = int32_t{};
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

    // Expands every DsFace into render ready vertices. Positions are kept in
    // raw quake orientation: the engine world convention is Z-up (fly camera
    // zenith, server snapshot origins and mdl geometry all use it), so a GL
    // orientation flip here would lay the map on its side. Normals come from
    // the face plane in the same quake orientation, the _side field is
    // ignored. Reference validation is all or nothing, one out of range
    // index fails the whole parse.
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
                auto edgeIndex = int64_t{};

                if ( surfEdge < 0 ) {
                    edgeIndex = -static_cast<int64_t>( surfEdge );
                } else {
                    edgeIndex = surfEdge;
                }

                if ( static_cast<size_t>( edgeIndex ) >= _edges.size() ) {
                    return std::unexpected( BspParseError::BadReference );
                }

                const auto& edge = _edges[static_cast<size_t>( edgeIndex )];

                auto vertIndex = size_t{};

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

                // Positions stay in quake orientation, Z is up in the
                // engine world convention.
                vertex._position = position;

                // Texture coordinates are computed on the raw quake position.
                vertex._texCoord[0] = ( ( position[0] * texInfo._vecs[0][0] ) + ( position[1] * texInfo._vecs[0][1] ) +
                                        ( position[2] * texInfo._vecs[0][2] ) + texInfo._vecs[0][3] ) /
                                      widthDivisor;
                vertex._texCoord[1] = ( ( position[0] * texInfo._vecs[1][0] ) + ( position[1] * texInfo._vecs[1][1] ) +
                                        ( position[2] * texInfo._vecs[1][2] ) + texInfo._vecs[1][3] ) /
                                      heightDivisor;

                vertex._normal = plane._normal;

                face._vertices.push_back( vertex );
            }

            geometry.push_back( std::move( face ) );
        }

        _faceGeometry = std::move( geometry );

        return {};
    }

    auto parse() -> std::expected<void, BspParseError> {
        if ( _bspData.size() < sizeof( DHeader ) ) {
            return std::unexpected( BspParseError::DataTooSmall );
        }

        // Little-endian host assumption.
        std::memcpy( &_bspHeader, _bspData.data(), sizeof( _bspHeader ) );

        if ( _bspHeader._version != d_bspVersion ) {
            return std::unexpected( BspParseError::BadVersion );
        }

        const auto planes = readLump<DPlane>( _bspData, _bspHeader._planes );

        if ( !planes.has_value() ) {
            return std::unexpected( planes.error() );
        }

        _planes = std::move( planes.value() );

        const auto vertices = readLump<DVertex>( _bspData, _bspHeader._vertices );

        if ( !vertices.has_value() ) {
            return std::unexpected( vertices.error() );
        }

        _vertices = std::move( vertices.value() );

        const auto texInfo = readLump<TexInfo>( _bspData, _bspHeader._texinfo );

        if ( !texInfo.has_value() ) {
            return std::unexpected( texInfo.error() );
        }

        _texInfo = std::move( texInfo.value() );

        const auto faces = readLump<DsFace>( _bspData, _bspHeader._faces );

        if ( !faces.has_value() ) {
            return std::unexpected( faces.error() );
        }

        _faces = std::move( faces.value() );

        const auto edges = readLump<DsEdge>( _bspData, _bspHeader._edges );

        if ( !edges.has_value() ) {
            return std::unexpected( edges.error() );
        }

        _edges = std::move( edges.value() );

        const auto surfEdges = readLump<int32_t>( _bspData, _bspHeader._ledges );

        if ( !surfEdges.has_value() ) {
            return std::unexpected( surfEdges.error() );
        }

        _surfEdges = std::move( surfEdges.value() );

        const auto lightData = readLump<std::byte>( _bspData, _bspHeader._lightmaps );

        if ( !lightData.has_value() ) {
            return std::unexpected( lightData.error() );
        }

        _lightData = std::move( lightData.value() );

        const auto textures = readTextures();

        if ( !textures.has_value() ) {
            return std::unexpected( textures.error() );
        }

        const auto geometry = buildFaceGeometry();

        if ( !geometry.has_value() ) {
            return std::unexpected( geometry.error() );
        }

        const auto entitiesLump = readLump<std::byte>( _bspData, _bspHeader._entities );

        if ( !entitiesLump.has_value() ) {
            return std::unexpected( entitiesLump.error() );
        }

        // Entity lump bytes convert into the raw entity text, one character
        // per byte, NUL padding included.
        auto entityText = std::string{};
        entityText.reserve( entitiesLump.value().size() );

        for ( const auto element : entitiesLump.value() ) {
            entityText.push_back( static_cast<char>( element ) );
        }

        // Entity text parses into the entity block list once, at parse
        // time, with the tolerant parser from the entities partition.
        auto entities = parseEntities( entityText );

        _entities = std::move( entities );

        const auto visibility = readLump<std::byte>( _bspData, _bspHeader._visilist );

        if ( !visibility.has_value() ) {
            return std::unexpected( visibility.error() );
        }

        _visibility = std::move( visibility.value() );

        const auto nodes = readLump<DsNode>( _bspData, _bspHeader._nodes );

        if ( !nodes.has_value() ) {
            return std::unexpected( nodes.error() );
        }

        _nodes = std::move( nodes.value() );

        // Every node plane reference must land inside the planes lump.
        for ( const auto& node : _nodes ) {
            if ( ( node._planeNum < 0 ) || ( static_cast<size_t>( node._planeNum ) >= _planes.size() ) ) {
                return std::unexpected( BspParseError::BadReference );
            }
        }

        const auto clipNodes = readLump<DsClipNode>( _bspData, _bspHeader._clipnodes );

        if ( !clipNodes.has_value() ) {
            return std::unexpected( clipNodes.error() );
        }

        _clipNodes = std::move( clipNodes.value() );

        // Every clipnode plane reference must land inside the planes lump,
        // negative children are leaf contents and stay unchecked.
        for ( const auto& clipNode : _clipNodes ) {
            if ( ( clipNode._planeNum < 0 ) || ( static_cast<size_t>( clipNode._planeNum ) >= _planes.size() ) ) {
                return std::unexpected( BspParseError::BadReference );
            }
        }

        const auto leaves = readLump<DsLeaf>( _bspData, _bspHeader._leaves );

        if ( !leaves.has_value() ) {
            return std::unexpected( leaves.error() );
        }

        _leaves = std::move( leaves.value() );

        const auto markFaces = readLump<uint16_t>( _bspData, _bspHeader._lface );

        if ( !markFaces.has_value() ) {
            return std::unexpected( markFaces.error() );
        }

        _markFaces = std::move( markFaces.value() );

        const auto models = readLump<DModel>( _bspData, _bspHeader._models );

        if ( !models.has_value() ) {
            return std::unexpected( models.error() );
        }

        _models = std::move( models.value() );

        // A map without any model carries no collision at all.
        if ( _models.empty() ) {
            return std::unexpected( BspParseError::BadReference );
        }

        // The world hull root must address a clipnode or a leaf contents.
        const auto worldRoot = _models.front()._headnode[1];

        if ( ( worldRoot >= 0 ) && ( static_cast<size_t>( worldRoot ) >= _clipNodes.size() ) ) {
            return std::unexpected( BspParseError::BadReference );
        }

        return {};
    }

private:
    // Binary BSP data blob.
    std::vector<std::byte> _bspData{};

    DHeader _bspHeader{};

    std::vector<DPlane> _planes{};
    std::vector<DVertex> _vertices{};
    std::vector<TexInfo> _texInfo{};
    std::vector<DsFace> _faces{};
    std::vector<DsEdge> _edges{};
    std::vector<int32_t> _surfEdges{};
    std::vector<BspTexture> _textures{};
    std::vector<BspFace> _faceGeometry{};
    std::vector<std::byte> _lightData{};

    std::vector<EntityRawData> _entities{};
    std::vector<std::byte> _visibility{};
    std::vector<DsNode> _nodes{};
    std::vector<DsClipNode> _clipNodes{};
    std::vector<DsLeaf> _leaves{};
    std::vector<uint16_t> _markFaces{};
    std::vector<DModel> _models{};
};

}  // namespace tire
