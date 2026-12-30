module;

#include <print>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <format>

export module models : bsp;

import algebra;
import log;
import common;

import : bspdef;
import : bsplumps;
import : bspheader;

namespace tire {

using namespace algebra;

// Atlas texture width in texels, one texel holds one 16x16 luxel sample.
constexpr auto d_bspAtlasWidth = uint32_t{ 2048 };

// Reads one lump of T elements out of the raw BSP data blob: bounds are
// checked against the data size, the lump size must be a multiple of the
// element size and the bytes are copied into a fresh vector.
export template <typename T>
auto readLump( std::span<const std::byte> data, const BspLumpEntry& entry )
    -> std::expected<std::vector<T>, std::string> {
    //

    if ( ( entry._offset < 0 ) || ( entry._size < 0 ) ) {
        return std::unexpected( std::format( "lump offset or size is negative" ) );
    }

    const auto offset = static_cast<size_t>( entry._offset );
    const auto size = static_cast<size_t>( entry._size );

    if ( ( offset > data.size() ) || ( size > data.size() - offset ) ) {
        return std::unexpected( std::format( "lump exceeds data bounds" ) );
    }

    if ( ( size % sizeof( T ) ) != 0 ) {
        return std::unexpected( std::format( "lump size is not a multiple of element size" ) );
    }

    auto elements = std::vector<T>{};

    // Приёмник — живой и выровненный. elements.resize(...) value-инициализирует
    // элементы, время жизни объектов уже началось. memcpy в уже созданный trivially copyable объект — легальный
    // способ присвоить ему значение по битам.
    elements.resize( size / sizeof( T ) );

    if ( size > 0 ) {
        std::memcpy( elements.data(), data.data() + offset, size );
    }

    return elements;
}

// ============================================================================
// ============== Bsp =========================================================
// ============================================================================

export struct Bsp final {
public:
    Bsp() = delete;

    Bsp( std::vector<std::byte> bspData )
        : _bspData{ std::move( bspData ) } {
        //
        // Reads BSP header blob and validates the data size and version.
        exception::require( ( _bspData.size() >= sizeof( BspHeader ) ),
                            [] { return "data is smaller than the BSP header"; } );

        std::memcpy( &_bspHeader, _bspData.data(), sizeof( _bspHeader ) );

        exception::require( ( _bspHeader._version == d_bspVersion ), [] { return "unsupported BSP version"; } );

        // Reads bsp lumps.
        const auto rawLumps = readRawLumps();

        exception::require(
            rawLumps.has_value(), [&rawLumps] { return std::format( "parsing failed: {}", rawLumps.error() ); },
            exception::ErrCode::RESOURCE );

        const auto worldRoot = _models.front()._headnode[1];

        // The world hull root must address a clipnode or a leaf contents.
        exception::require( ( ( worldRoot < 0 ) || ( static_cast<size_t>( worldRoot ) < _clipNodes.size() ) ),
                            [] { return "world hull root is outside clip nodes"; } );

        // Process data.
        readTextures();
        buildFaceGeometry();
        buildLightmapAtlas();
        processFaceGeometry();
    }

    Bsp( const Bsp& other ) = default;
    Bsp( Bsp&& other ) = default;

    auto operator=( const Bsp& other ) -> Bsp& = default;
    auto operator=( Bsp&& other ) -> Bsp& = default;

    ~Bsp() = default;

    [[nodiscard]]
    auto header() const -> BspHeader {
        //
        return _bspHeader;
    }

    [[nodiscard]]
    auto planes() const -> std::vector<BspPlane> {
        //
        return _planes;
    }

    [[nodiscard]]
    auto nodes() const -> std::vector<BspNodeShort> {
        //
        return _nodes;
    }

    [[nodiscard]]
    auto leaves() const -> std::vector<BspLeafShort> {
        //
        return _leaves;
    }

    [[nodiscard]]
    auto visibility() const -> std::vector<std::byte> {
        //
        return _visibility;
    }

    [[nodiscard]]
    auto clipNodes() const -> std::vector<BspClipNodeShort> {
        //
        return _clipNodes;
    }

    [[nodiscard]]
    auto models() const -> std::vector<BspModel> {
        //
        return _models;
    }

    [[nodiscard]]
    auto vertices() const -> std::vector<BspVertex> {
        //
        return _vertices;
    }

    [[nodiscard]]
    auto texInfo() const -> std::vector<BspTexInfo> {
        //
        return _texInfo;
    }

    [[nodiscard]]
    auto faces() const -> std::vector<BspFaceShort> {
        //
        return _faces;
    }

    [[nodiscard]]
    auto edges() const -> std::vector<BspEdgeShort> {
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

    // Processed face geometry baked at parse time: flat triangle lists, fan
    // triangulated, with the lightmap atlas coordinates already written into
    // each vertex.
    [[nodiscard]]
    auto faceGeometry() const -> std::vector<BspFaceGeometry> {
        //
        return _faceGeometry;
    }

    [[nodiscard]]
    auto faceGeometry( const BspModel& model ) const -> std::span<const BspFaceGeometry> {
        const auto firstFace = static_cast<size_t>( model._firstFace );
        const auto numFaces = static_cast<size_t>( model._numFaces );

        return std::span<const BspFaceGeometry>{ _faceGeometry }.subspan( firstFace, numFaces );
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

    // Lightmap atlas built at parse time: per-face luxel extents, shelf
    // packing into the fixed width atlas and expansion of the style 0
    // lightmap samples to RGBA.
    //
    // Faces skipped by the parser, degenerate faces and faces without
    // a lightmap keep an unlit block and sample the shared white texel
    // at atlas (0, 0), which the shelf packer reserves and the pre-fill
    // keeps fullbright.
    [[nodiscard]]
    auto lightmapAtlas() const -> BspLightmapAtlas {
        //
        return _lightmapAtlas;
    }

private:
    // Texture with four mip levels.
    struct Miptex {
        std::array<char, 16> _name{};
        uint32_t _width{};
        uint32_t _height{};
        std::array<uint32_t, d_mipLevels> _offsets{};
    };

    // Texture lump directory, offsets to miptex structs.
    //
    // On disk the lump starts with the count of Miptex entries followed by
    // nummiptex int32 offsets from the lump start to each Miptex struct.
    //
    //  A -1 offset marks a missing texture whose slot stays empty so TexInfo::_miptex
    // indexing remains valid.
    //
    // _dataOfs materializes that variable length
    // directory at parse time.
    struct BspMiptexLump {
        int32_t _numMiptex{};
        std::vector<int32_t> _dataOfs{};
    };

private:
    // Reads every raw lump of the bsp blob into the decoded lump members and
    // validates node, clipnode and model references on the way.
    auto readRawLumps() -> std::expected<void, std::string> {
        // Read planes.
        {
            auto lump = readLump<BspPlane>( _bspData, _bspHeader._planes );

            if ( !lump.has_value() ) {
                return std::unexpected( lump.error() );
            }

            _planes = std::move( lump.value() );
        }

        {
            auto lump = readLump<BspVertex>( _bspData, _bspHeader._vertices );

            if ( !lump.has_value() ) {
                return std::unexpected( lump.error() );
            }

            _vertices = std::move( lump.value() );
        }

        {
            auto lump = readLump<BspTexInfo>( _bspData, _bspHeader._texinfo );

            if ( !lump.has_value() ) {
                return std::unexpected( lump.error() );
            }

            _texInfo = std::move( lump.value() );
        }

        {
            auto lump = readLump<BspFaceShort>( _bspData, _bspHeader._faces );

            if ( !lump.has_value() ) {
                return std::unexpected( lump.error() );
            }

            _faces = std::move( lump.value() );
        }

        {
            auto lump = readLump<BspEdgeShort>( _bspData, _bspHeader._edges );

            if ( !lump.has_value() ) {
                return std::unexpected( lump.error() );
            }

            _edges = std::move( lump.value() );
        }

        {
            auto lump = readLump<int32_t>( _bspData, _bspHeader._ledges );

            if ( !lump.has_value() ) {
                return std::unexpected( lump.error() );
            }

            _surfEdges = std::move( lump.value() );
        }

        {
            auto lump = readLump<std::byte>( _bspData, _bspHeader._lightmaps );

            if ( !lump.has_value() ) {
                return std::unexpected( lump.error() );
            }

            _lightData = std::move( lump.value() );
        }

        {
            const auto lump = readLump<std::byte>( _bspData, _bspHeader._entities );

            if ( !lump.has_value() ) {
                return std::unexpected( lump.error() );
            }

            // Entity lump bytes converted into the raw entity text.
            auto entityText = std::string{};
            entityText.reserve( lump.value().size() );

            // NOTE: Maybe more C++ way to convert sequence of bytes
            // intu sequence of ASCII caracters?
            for ( const auto element : lump.value() ) {
                entityText.push_back( static_cast<char>( element ) );
            }

            // Entity text parses into the entity block list once, at parse
            // time, with the tolerant parser below.
            auto entities = parseEdicts( entityText );

            _entities = std::move( entities );
        }

        {
            auto lump = readLump<std::byte>( _bspData, _bspHeader._visilist );

            if ( !lump.has_value() ) {
                return std::unexpected( lump.error() );
            }

            _visibility = std::move( lump.value() );
        }

        {
            auto lump = readLump<BspNodeShort>( _bspData, _bspHeader._nodes );

            if ( !lump.has_value() ) {
                return std::unexpected( lump.error() );
            }

            _nodes = std::move( lump.value() );

            // NOTE: For loop just for checks.
            for ( const auto& node : _nodes ) {
                // === PARANOID ===
                exception::require(
                    ( ( node._planeNum >= 0 ) && ( static_cast<size_t>( node._planeNum ) < _planes.size() ) ),
                    [] { return "node plane index is out of range"; } );
                // ================
            }
        }

        {
            auto lump = readLump<BspClipNodeShort>( _bspData, _bspHeader._clipnodes );

            if ( !lump.has_value() ) {
                return std::unexpected( lump.error() );
            }

            _clipNodes = std::move( lump.value() );

            // Every clipnode plane reference must land inside the planes lump,
            // non-negative children must land inside the clipnodes lump, negative
            // children are leaf contents and stay unchecked.
            //
            // NOTE: For loop just for checks.
            for ( const auto& clipNode : _clipNodes ) {
                // === PARANOID ===
                exception::require(
                    ( ( clipNode._planeNum >= 0 ) && ( static_cast<size_t>( clipNode._planeNum ) < _planes.size() ) ),
                    [] { return "clip node plane index is out of range"; } );
                // ================

                for ( const auto child : clipNode._children ) {
                    // === PARANOID ===
                    exception::require( ( ( child < 0 ) || ( static_cast<size_t>( child ) < _clipNodes.size() ) ),
                                        [] { return "clip node child index is out of range"; } );
                    // ================
                }
            }
        }

        {
            auto lump = readLump<BspLeafShort>( _bspData, _bspHeader._leaves );

            if ( !lump.has_value() ) {
                return std::unexpected( lump.error() );
            }

            _leaves = std::move( lump.value() );
        }

        {
            auto lump = readLump<uint16_t>( _bspData, _bspHeader._lface );

            if ( !lump.has_value() ) {
                return std::unexpected( lump.error() );
            }

            _markFaces = std::move( lump.value() );
        }

        {
            auto lump = readLump<BspModel>( _bspData, _bspHeader._models );

            if ( !lump.has_value() ) {
                return std::unexpected( lump.error() );
            }

            _models = std::move( lump.value() );

            // NOTE: For loop just for checks.
            for ( const auto& model : _models ) {
                // === PARANOID ===
                exception::require( ( ( model._firstFace >= 0 ) && ( model._numFaces >= 0 ) ),
                                    [&] { return "model face range is negative"; } );
                // ================

                const auto firstFace = static_cast<size_t>( model._firstFace );
                const auto numFaces = static_cast<size_t>( model._numFaces );

                // === PARANOID ===
                exception::require( ( ( firstFace <= _faces.size() ) && ( numFaces <= ( _faces.size() - firstFace ) ) ),
                                    [&] { return "model face range exceeds faces lump"; } );
                // ================
            }

            // A map without any model carries no collision at all.
            //
            // === PARANOID ===
            exception::require( ( !_models.empty() ), [&] { return "models lump is empty"; } );
            // ================
        }

        return {};
    }

    // Parses the miptex lump, texture offsets are relative to the lump start
    // and slots with a -1 offset keep an empty entry so miptex indexing stays
    // valid.
    auto readTextures() -> void {
        const auto& lump = _bspHeader._miptex;

        // === PARANOID ===
        exception::require( ( ( lump._offset <= _bspData.size() ) && ( lump._size <= _bspData.size() - lump._offset ) ),
                            [&] { return "miptex lump exceeds data bounds"; } );

        exception::require( lump._size >= sizeof( int32_t ), [&] { return "miptex lump is missing texture count"; } );
        // ================

        auto directory = BspMiptexLump{};
        std::memcpy( &directory._numMiptex, _bspData.data() + lump._offset, sizeof( directory._numMiptex ) );

        // === PARANOID ===
        exception::require( ( ( directory._numMiptex >= 0 ) && ( directory._numMiptex <= d_maxMapTextures ) ),
                            [&] { return "miptex texture count is out of range"; } );
        // ================

        const auto offsetsSize = static_cast<size_t>( directory._numMiptex ) * sizeof( int32_t );

        // === PARANOID ===
        exception::require( ( sizeof( int32_t ) + offsetsSize ) <= lump._size,
                            [&] { return "miptex offset table exceeds lump bounds"; } );
        // ================

        directory._dataOfs.resize( static_cast<size_t>( directory._numMiptex ) );

        if ( offsetsSize > 0 ) {
            std::memcpy( directory._dataOfs.data(), _bspData.data() + lump._offset + sizeof( int32_t ), offsetsSize );
        }

        auto textures = std::vector<BspTexture>{};
        textures.resize( directory._dataOfs.size() );

        for ( size_t i{ 0 }; i < textures.size(); ++i ) {
            const auto slotOffset = directory._dataOfs[i];

            // Slot offset -1 marks a missing texture, the slot keeps an empty
            // entry so miptex indexing stays valid.
            if ( slotOffset == -1 ) {
                continue;
            }

            const auto miptexOffset = lump._offset + static_cast<size_t>( slotOffset );

            // === PARANOID ===
            exception::require(
                ( ( miptexOffset <= _bspData.size() ) && ( sizeof( Miptex ) <= _bspData.size() - miptexOffset ) ),
                [&] { return "miptex header exceeds data bounds"; } );
            // ================

            auto miptex = Miptex{};
            std::memcpy( &miptex, _bspData.data() + miptexOffset, sizeof( miptex ) );

            // Texture names on disk are not guaranteed to be NUL terminated,
            // bound the name to the first NUL or the full 16 bytes.
            size_t nameLength{ 0 };
            while ( ( nameLength < miptex._name.size() ) && ( miptex._name[nameLength] != '\0' ) ) {
                ++nameLength;
            }

            textures[i]._name = std::string{ miptex._name.data(), nameLength };

            // A leading '{' marks a Quake masked (transparent) texture, the
            // flag is stored and the prefix stripped from the name.
            if ( textures[i]._name.starts_with( '{' ) ) {
                textures[i]._masked = true;
                textures[i]._name = textures[i]._name.substr( 1 );
            } else {
                textures[i]._masked = false;
            }

            textures[i]._width = miptex._width;
            textures[i]._height = miptex._height;

            // Level i lives at miptexOffset + offsets[i], its dimensions are
            // the level 0 ones halved i times, floored at one texel.
            for ( size_t level{ 0 }; level < static_cast<size_t>( d_mipLevels ); ++level ) {
                const auto levelOffset = miptexOffset + static_cast<size_t>( miptex._offsets[level] );
                const auto levelWidth = std::max( miptex._width >> level, 1u );
                const auto levelHeight = std::max( miptex._height >> level, 1u );
                const auto levelCount = static_cast<size_t>( levelWidth ) * static_cast<size_t>( levelHeight );

                // === PARANOID ===
                exception::require(
                    ( ( levelOffset <= _bspData.size() ) && ( levelCount <= _bspData.size() - levelOffset ) ),
                    [&] { return "mip level pixels exceed data bounds"; } );
                // ================

                textures[i]._pixels[level].resize( levelCount );

                if ( levelCount > 0 ) {
                    std::memcpy( textures[i]._pixels[level].data(), _bspData.data() + levelOffset, levelCount );
                }
            }
        }

        _textures = std::move( textures );
    }

    // Computes the lightmap atlas from the parsed face geometry.
    //
    // Per-face luxel extents, shelf packing into the fixed width atlas and expansion
    // of the style 0 lightmap samples to RGBA.
    //
    // Faces skipped by the parser degenerate faces and faces without
    // a lightmap keep an unlit block and sample the shared white texel
    // at atlas (0, 0), which the shelf packer reserves and the pre-fill
    // keeps fullbright.
    auto buildLightmapAtlas() -> void {
        // Per-face lightmap block bookkeeping, index aligned with the face
        // arrays.
        //
        /// Entries with _lit == false use the shared white texel.
        auto blocks = std::vector<BspLightmapBlock>{};
        blocks.resize( _faceGeometry.size() );

        // Pass one.
        //
        // Compute the raw texcoord extents and the 16-unit grid
        // block dimensions of every lightmapped face, then shelf pack the
        // blocks into the fixed width atlas to obtain positions and the
        // total atlas height.
        auto shelfX = uint32_t{ 1 };
        auto shelfY = uint32_t{ 0 };
        auto shelfHeight = uint32_t{ 1 };

        auto atlasHeight = uint32_t{ 1 };

        for ( size_t i{ 0 }; i < _faceGeometry.size(); ++i ) {
            const auto& face = _faceGeometry[i];

            // Faces skipped by the parser or degenerate faces carry no
            // geometry and no lightmap.
            if ( face._vertices.size() < 3 ) {
                continue;
            }

            const auto& bspFace = _faces[i];

            if ( ( bspFace._lightOffset < 0 ) || ( bspFace._styles[0] == 255 ) ) {
                continue;
            }

            const auto& texInfo = _texInfo[static_cast<size_t>( face._texInfo )];

            // Sky and liquid surfaces carry no lightmap by contract, they
            // are drawn fullbright through the shared white texel.
            if ( ( texInfo._flags & d_texSpecial ) != 0 ) {
                continue;
            }

            if ( _lightData.empty() ) {
                continue;
            }

            const auto& texture = _textures[static_cast<size_t>( texInfo._miptex )];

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
            exception::require( ( block._smax <= d_bspAtlasWidth ),
                                [&] { return std::format( "face {} lightmap is wider than atlas", i ); } );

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

        // Pass two.
        //
        // Copy the style 0 lightmap samples of every lit face into
        // its atlas block, expanding the single byte brightness samples to
        // RGBA with r = g = b = sample and full alpha.
        for ( size_t i{ 0 }; i < _faceGeometry.size(); ++i ) {
            const auto& block = blocks[i];

            if ( !block._lit ) {
                continue;
            }

            const auto sampleCount = static_cast<int64_t>( block._smax ) * static_cast<int64_t>( block._tmax );
            const auto sampleEnd = static_cast<int64_t>( block._lightOffset ) + sampleCount;

            exception::require( ( sampleEnd <= static_cast<int64_t>( _lightData.size() ) ),
                                [&] { return std::format( "face {} lightmap samples exceed lighting lump", i ); } );

            for ( size_t row{ 0 }; row < block._tmax; ++row ) {
                const auto srcBase = static_cast<size_t>( block._lightOffset ) + row * block._smax;
                const auto dstBase =
                    ( ( static_cast<size_t>( block._atlasY ) + row ) * static_cast<size_t>( atlasWidth ) +
                      static_cast<size_t>( block._atlasX ) ) *
                    4;

                for ( size_t col{ 0 }; col < block._smax; ++col ) {
                    const auto sample = std::to_integer<uint8_t>( _lightData[srcBase + col] );

                    atlasPixels[dstBase + col * 4 + 0] = sample;
                    atlasPixels[dstBase + col * 4 + 1] = sample;
                    atlasPixels[dstBase + col * 4 + 2] = sample;
                }
            }
        }

        // return
        _lightmapAtlas = BspLightmapAtlas{
            //
            ._width = atlasWidth,
            ._height = atlasHeight,
            ._pixels = std::move( atlasPixels ),
            ._blocks = std::move( blocks ),
        };
    }

    // Expands every BspFace into render ready vertices. Positions are kept in
    // raw quake orientation.
    //
    // The engine world convention is Z-up (fly camera
    // zenith, server snapshot origins and mdl geometry all use it), so a GL
    // orientation flip here would lay the map on its side. Normals come from
    // the face plane in the same quake orientation, the _side field is
    // ignored. Reference validation is all or nothing, one out of range
    // index fails the whole parse.
    auto buildFaceGeometry() -> void {
        //

        auto geometry = std::vector<BspFaceGeometry>{};
        geometry.reserve( _faces.size() );

        for ( size_t i{ 0 }; i < _faces.size(); ++i ) {
            const auto& bspFace = _faces[i];

            // === PARANOID ===
            exception::require(
                ( ( bspFace._planeNum >= 0 ) && ( static_cast<size_t>( bspFace._planeNum ) < _planes.size() ) ),
                [] { return "face plane index is out of range"; } );

            exception::require(
                ( ( bspFace._texInfo >= 0 ) && ( static_cast<size_t>( bspFace._texInfo ) < _texInfo.size() ) ),
                [] { return "face texture info index is out of range"; } );

            exception::require( ( ( bspFace._firstEdge >= 0 ) && ( bspFace._numEdges >= 0 ) ),
                                [] { return "face edge range is negative"; } );
            // ================

            const auto firstEdge = static_cast<size_t>( bspFace._firstEdge );
            const auto numEdges = static_cast<size_t>( bspFace._numEdges );

            // === PARANOID ===
            exception::require( ( ( firstEdge <= _surfEdges.size() ) && ( numEdges <= _surfEdges.size() - firstEdge ) ),
                                [] { return "face edge range exceeds surfedges lump"; } );
            // ================

            auto face = BspFaceGeometry{ ._texInfo = bspFace._texInfo };

            const auto& texInfo = _texInfo[static_cast<size_t>( bspFace._texInfo )];
            const auto& plane = _planes[static_cast<size_t>( bspFace._planeNum )];

            // Faces without a texture or with a trigger or clip texture carry
            // no renderable geometry, keep them as empty entries.
            if ( ( texInfo._miptex < 0 ) || ( static_cast<size_t>( texInfo._miptex ) >= _textures.size() ) ) {
                geometry.push_back( std::move( face ) );
                continue;
            }

            const auto& texture = _textures[static_cast<size_t>( texInfo._miptex )];

            if ( ( texture._name == "trigger" ) || ( texture._name == "clip" ) ) {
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

                // A negative surfedge marks a counterclockwise edge use.
                // Another wierd BSP format stuff...
                const auto isCounterclockwise = ( surfEdge < 0 );

                const auto edgeIndex = std::abs( surfEdge );

                // === PARANOID ===
                exception::require( ( edgeIndex < _edges.size() ),
                                    [&] { return "surface edge index is out of range"; } );
                // ================

                const auto& edge = _edges[static_cast<size_t>( edgeIndex )];

                auto vertIndex = size_t{};

                if ( isCounterclockwise ) {
                    vertIndex = static_cast<size_t>( edge._v[1] );
                } else {
                    vertIndex = static_cast<size_t>( edge._v[0] );
                }

                // === PARANOID ===
                exception::require( ( vertIndex < _vertices.size() ),
                                    [] { return "edge vertex index is out of range"; } );
                // ================

                const auto& position = _vertices[vertIndex]._point;

                auto vertex = BspFaceVertex{ //
                                             ._position = position,
                                             ._normal = plane._normal };

                // Texture coordinates are computed on the raw quake position.
                vertex._texCoord[0] = ( ( position[0] * texInfo._vecs[0][0] ) + ( position[1] * texInfo._vecs[0][1] ) +
                                        ( position[2] * texInfo._vecs[0][2] ) + texInfo._vecs[0][3] ) /
                                      widthDivisor;

                vertex._texCoord[1] = ( ( position[0] * texInfo._vecs[1][0] ) + ( position[1] * texInfo._vecs[1][1] ) +
                                        ( position[2] * texInfo._vecs[1][2] ) + texInfo._vecs[1][3] ) /
                                      heightDivisor;

                vertex._textureIndex = static_cast<uint32_t>( texInfo._miptex );

                face._vertices.push_back( vertex );
            }

            geometry.push_back( std::move( face ) );
        }

        _faceGeometry = std::move( geometry );
    }

    // Bakes the per-face fan vertex lists into flat triangle lists with
    // lightmap atlas coordinates.
    //
    // Every face with at least three fan vertices is triangulated
    // as (v0, vi, vi+1) and each output vertex copies position, normal
    // and texture coordinate from its fan vertex. Mapping the raw texcoord
    // into the face atlas block with a half texel inset. Unlit faces
    // sample the center of the shared white texel at(0, 0).
    //
    // Faces skipped by the parser and degenerate faces keep an
    // empty triangle list.
    auto processFaceGeometry() -> void {
        const auto& atlas = _lightmapAtlas;

        for ( size_t i{ 0 }; i < _faceGeometry.size(); ++i ) {
            auto& face = _faceGeometry[i];
            const auto& block = atlas._blocks[i];
            const auto& faceVertices = face._vertices;

            // Faces skipped by the parser or degenerate faces carry no
            // geometry and no lightmap, they keep an empty triangle list.
            if ( faceVertices.size() < 3 ) {
                face._vertices.clear();
                continue;
            }

            const auto& texInfo = _texInfo[static_cast<size_t>( face._texInfo )];
            const auto& texture = _textures[static_cast<size_t>( texInfo._miptex )];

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

            auto processed = std::vector<BspFaceVertex>{};
            processed.reserve( ( faceVertices.size() - 2 ) * 3 );

            auto pushVertex = [&processed, &block, widthDivisor, heightDivisor,
                               &atlas]( const BspFaceVertex& vertex ) -> void {
                auto baked = vertex;

                if ( block._lit ) {
                    const auto rawS = vertex._texCoord[0] * widthDivisor;
                    const auto rawT = vertex._texCoord[1] * heightDivisor;

                    baked._lmCoord[0] =
                        ( static_cast<float>( block._atlasX ) + ( rawS - block._minsS ) / d_bspLuxelSize + 0.5f ) /
                        static_cast<float>( atlas._width );
                    baked._lmCoord[1] =
                        ( static_cast<float>( block._atlasY ) + ( rawT - block._minsT ) / d_bspLuxelSize + 0.5f ) /
                        static_cast<float>( atlas._height );
                } else {
                    baked._lmCoord[0] = 0.5f / static_cast<float>( atlas._width );
                    baked._lmCoord[1] = 0.5f / static_cast<float>( atlas._height );
                }

                processed.push_back( baked );
            };

            // Fan triangulation: (v0, vi, vi+1) for vi in [1, count - 2].
            for ( size_t fan{ 1 }; ( fan + 1 ) < faceVertices.size(); ++fan ) {
                pushVertex( faceVertices[0] );
                pushVertex( faceVertices[fan] );
                pushVertex( faceVertices[fan + 1] );
            }

            face._vertices = std::move( processed );
        }
    }

    // Parses the entity lump text (all BSP edicts data as
    // single string) into a list of key/value entities.
    // (ED_ParseEdict).
    //
    //  edict example block:
    //
    //  {
    //      "spawnflags" "3072"
    //      "wait" "5"
    //      "sounds" "2"
    //      "message" "You can jump across..."
    //      "classname" "trigger_multiple"
    //      "targetname" "t32"
    //      "model" "*50"
    //  }
    //
    // One brace block per entity, "key" "value" pairs, keys and values
    // truncated to the engine limits. Stray tokens between blocks are
    // tolerated, an unterminated block keeps what was parsed.
    auto parseEdicts( std::string_view text ) -> std::vector<EntityRawData> {
        //
        // Skips whitespace, reads quoted strings with the
        // quotes stripped and single character braces.
        const auto parseToken = []( std::string_view data, size_t& pos ) -> std::optional<std::string_view> {
            // Skip leading whitespace.
            while ( ( pos < data.size() ) && ( data[pos] <= ' ' ) ) {
                ++pos;
            }

            // Whitespace only?
            if ( pos >= data.size() ) {
                return std::nullopt;
            }

            // Leading quote arrive...
            if ( data[pos] == '"' ) {
                ++pos;

                const auto start = pos;

                // ...advance to closing quote.
                while ( ( pos < data.size() ) && ( data[pos] != '"' ) ) {
                    ++pos;
                }

                // All nice - we got a quote-enclosed token.
                const auto token = data.substr( start, pos - start );

                if ( pos < data.size() ) {
                    // Consume the closing quote.
                    ++pos;
                }

                return token;
            }

            // A token consist single character '{' or '}'.
            if ( ( data[pos] == '{' ) || ( data[pos] == '}' ) ) {
                const auto token = data.substr( pos, 1 );

                ++pos;

                return token;
            }

            // Regular word, ends at whitespace.
            const auto start = pos;

            while ( ( pos < data.size() ) && ( data[pos] > ' ' ) ) {
                ++pos;
            }

            return data.substr( start, pos - start );
        };  // End of lambda.

        auto entities = std::vector<EntityRawData>{};

        auto pos = size_t{ 0 };

        while ( true ) {
            const auto token = parseToken( text, pos );

            if ( !token.has_value() ) {
                break;
            }

            if ( token.value() != "{" ) {
                continue;
            }

            auto entity = EntityRawData{};

            while ( true ) {
                // TODO: Add a parse time edict key checker - keys
                // must belongs to set of some predefined "keywords".
                const auto key = parseToken( text, pos );

                if ( !key.has_value() ) {
                    break;
                }

                if ( key.value() == "}" ) {
                    break;
                }

                const auto value = parseToken( text, pos );

                if ( !value.has_value() ) {
                    break;
                }

                auto keyName = std::string{ key.value() };
                auto valueText = std::string{ value.value() };

                if ( keyName.size() > d_maxKey ) {
                    keyName.resize( d_maxKey );
                }

                if ( valueText.size() > d_maxValue ) {
                    valueText.resize( d_maxValue );
                }

                entity.append( std::move( keyName ), std::move( valueText ) );
            }

            entities.push_back( std::move( entity ) );
        }

        return entities;
    }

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

private:
    // This bsp level (map) name.
    std::string _name{};

    // Binary BSP data blob.
    std::vector<std::byte> _bspData{};

    // The header itself.
    BspHeader _bspHeader{};

    // Decoded bsp lumps, as it presents in file.
    std::vector<BspPlane> _planes{};
    std::vector<BspVertex> _vertices{};
    std::vector<BspTexInfo> _texInfo{};
    std::vector<BspFaceShort> _faces{};
    std::vector<BspEdgeShort> _edges{};
    std::vector<int32_t> _surfEdges{};
    std::vector<std::byte> _lightData{};

    std::vector<EntityRawData> _entities{};

    std::vector<std::byte> _visibility{};
    std::vector<BspNodeShort> _nodes{};
    std::vector<BspClipNodeShort> _clipNodes{};
    std::vector<BspLeafShort> _leaves{};
    std::vector<uint16_t> _markFaces{};

    // 0 - world, other - doors, platforms submodels.
    std::vector<BspModel> _models{};

    // Decoded and placed in more convinient layout bsp data.
    std::vector<BspTexture> _textures{};
    std::vector<BspFaceGeometry> _faceGeometry{};

    BspLightmapAtlas _lightmapAtlas{};
};

}  // namespace tire
