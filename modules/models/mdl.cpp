
module;

#include <vector>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <format>
#include <utility>

export module models : mdl;

import common;

import : mdldef;

namespace tire {

// ============================================================================
// ============== Mdl =========================================================
// ============================================================================

export struct Mdl final {
public:
    Mdl() = delete;

    Mdl( std::vector<std::byte> mdlData )
        : _data{ std::move( mdlData ) } {
        //

        exception::require(
            _data.size() > sizeof( MdlHeader ), [] { return "data too small"; }, exception::ErrCode::RESOURCE );

        std::memcpy( &_mdlHeader, _data.data(), sizeof( MdlHeader ) );

        exception::require(
            _mdlHeader._ident == d_mdlMagic, [] { return "bad magic failed"; }, exception::ErrCode::RESOURCE );

        exception::require(
            _mdlHeader._version == 6, [] { return "unsupported version"; }, exception::ErrCode::RESOURCE );

        // === paranoid ===
        // exception::require( _mdlHeader._numSkins == 1, [] { return "skin count != 1"; }, exception::ErrCode::RESOURCE );

        // exception::require( ( _mdlHeader._skinWidth > 1 ) || ( _mdlHeader._skinHeight > 1 ),
        //                     [] { return "invalid skin dimansions"; }, exception::ErrCode::RESOURCE );

        // exception::require( _mdlHeader._numVerts > 1, [] { return "no vertices"; }, exception::ErrCode::RESOURCE );

        // exception::require( _mdlHeader._numTris >= 1, [] { return "no triangles"; }, exception::ErrCode::RESOURCE );

        // exception::require( _mdlHeader._numFrames >= 1, [] { return "no frames"; }, exception::ErrCode::RESOURCE );
        // ===============

        // Skip header.
        _offset += sizeof( MdlHeader );

        auto skins = parseSkins( _mdlHeader._numSkins, _mdlHeader._skinWidth, _mdlHeader._skinHeight );

        // if ( !skins.has_value() ) {
        // }

        auto texCoords = parseTexCoords( _mdlHeader._numVerts );

        // if ( !texCoords.has_value() ) {
        // }

        auto triangles = parseTriangles( _mdlHeader._numTris );

        // if ( !triangles.has_value() ) {
        // }

        auto frames = parseFrames( _mdlHeader._numVerts, _mdlHeader._numFrames );

        // if ( !frames.has_value() ) {
        // }

        _skins = std::move( skins );
        _texCoords = std::move( texCoords );
        _triangles = std::move( triangles );
        _frames = std::move( frames );

        // if ( _offset != _data.size() ) {
        // }
    }

    Mdl( const Mdl& other ) = default;
    Mdl( Mdl&& other ) = default;

    auto operator=( const Mdl& other ) -> Mdl& = default;
    auto operator=( Mdl&& other ) -> Mdl& = default;

    ~Mdl() = default;

    [[nodiscard]]
    auto header() const -> MdlHeader {
        //
        return _mdlHeader;
    }

    [[nodiscard]]
    auto skins() const -> std::vector<MdlSkin> {
        //
        return _skins;
    }

    [[nodiscard]]
    auto texCoords() const -> std::vector<MdlTexCoord> {
        //
        return _texCoords;
    }

    [[nodiscard]]
    auto triangles() const -> std::vector<MdlTriangle> {
        //
        return _triangles;
    }

    [[nodiscard]]
    auto frames() const -> std::vector<MdlFrame> {
        //
        return _frames;
    }

private:
    // DEAR AGENT: introduce a concept for this.
    template <typename T>
    auto read() -> T {
        if constexpr ( std::is_same_v<T, int32_t> ) {
            auto value{ int32_t{} };

            std::memcpy( &value, _data.data() + _offset, sizeof( value ) );
            _offset += sizeof( value );

            return value;
        } else if constexpr ( std::is_same_v<T, float> ) {
            auto value{ float{} };

            std::memcpy( &value, _data.data() + _offset, sizeof( value ) );
            _offset += sizeof( value );

            return value;
        } else if constexpr ( std::is_same_v<T, MdlVertex> ) {
            auto vertex = MdlVertex{};

            std::memcpy( &vertex, _data.data() + _offset, sizeof( vertex ) );
            _offset += sizeof( vertex );

            return vertex;
        } else if constexpr ( std::is_same_v<T, std::array<char, d_mdlNameSize>> ) {
            auto name = std::array<char, d_mdlNameSize>{};

            std::memcpy( name.data(), _data.data() + _offset, d_mdlNameSize );
            _offset += d_mdlNameSize;

            return name;
        } else {
            static_assert( false, "unsupported type" );
        }
    }

    auto read( size_t count ) -> std::vector<std::byte> {
        auto bytes = std::vector<std::byte>{};
        bytes.resize( count );

        if ( count > 0 ) {
            std::memcpy( bytes.data(), _data.data() + _offset, count );
        }

        _offset += count;

        return bytes;
    }

    // Parses numSkins skin entries, each a single skinWidth * skinHeight
    // palette-index image or an animated group of images with cumulative end-time
    // intervals.
    auto parseSkins( int32_t numSkins, int32_t skinWidth, int32_t skinHeight ) -> std::vector<MdlSkin> {
        //

        auto skins = std::vector<MdlSkin>{};

        const auto imageSize = static_cast<size_t>( skinWidth ) * static_cast<size_t>( skinHeight );

        for ( size_t i{ 0 }; i < static_cast<size_t>( numSkins ); ++i ) {
            const auto rawType = read<int32_t>();

            auto skin = MdlSkin{};

            if ( rawType == 0 ) {
                skin._type = MdlSkinType::SINGLE;

                auto image = read( imageSize );
                skin._images.push_back( std::move( image ) );

            } else {
                skin._type = MdlSkinType::GROUP;

                const auto count = read<int32_t>();
                const auto images = static_cast<size_t>( count );

                for ( size_t j{ 0 }; j < images; ++j ) {
                    const auto interval = read<float>();
                    skin._intervals.push_back( interval );
                }

                for ( size_t j{ 0 }; j < images; ++j ) {
                    auto image = read( imageSize );
                    skin._images.push_back( std::move( image ) );
                }
            }

            skins.push_back( std::move( skin ) );
        }

        return skins;
    }

    // Parses numVerts texture coordinates, 12 bytes each.
    auto parseTexCoords( int32_t numVerts ) -> std::vector<MdlTexCoord> {
        auto texCoords = std::vector<MdlTexCoord>{};

        for ( size_t i{ 0 }; i < static_cast<size_t>( numVerts ); ++i ) {
            const auto onseam = read<int32_t>();
            const auto s = read<int32_t>();
            const auto t = read<int32_t>();

            auto texCoord = MdlTexCoord{};

            texCoord._onseam = onseam;
            texCoord._s = s;
            texCoord._t = t;

            texCoords.push_back( texCoord );
        }

        return texCoords;
    }

    // Parses numTris triangles, 16 bytes each.
    auto parseTriangles( int32_t numTris ) -> std::vector<MdlTriangle> {
        auto triangles = std::vector<MdlTriangle>{};

        for ( size_t i{ 0 }; i < static_cast<size_t>( numTris ); ++i ) {
            const auto facesFront = read<int32_t>();

            const auto vertex0 = read<int32_t>();
            const auto vertex1 = read<int32_t>();
            const auto vertex2 = read<int32_t>();

            auto triangle = MdlTriangle{};

            triangle._facesFront = facesFront;
            triangle._vertex[0] = vertex0;
            triangle._vertex[1] = vertex1;
            triangle._vertex[2] = vertex2;

            triangles.push_back( triangle );
        }

        return triangles;
    }

    // Reads one pose: bbox min and max, name and numVerts packed vertices,
    // 4 bytes each.
    auto readPose( int32_t numVerts ) -> MdlSimpleFrame {
        const auto bboxMin = read<MdlVertex>();
        const auto bboxMax = read<MdlVertex>();
        const auto name = read<std::array<char, d_mdlNameSize>>();

        auto verts = std::vector<MdlVertex>{};

        for ( size_t i{ 0 }; i < static_cast<size_t>( numVerts ); ++i ) {
            const auto vertex = read<MdlVertex>();
            verts.push_back( vertex );
        }

        return MdlSimpleFrame{ bboxMin, bboxMax, name, std::move( verts ) };
    }

    // Parses numFrames frame entries, each a single pose or an animated group of
    // poses with cumulative end-time intervals, group subframes carry no type
    // field of their own.
    auto parseFrames( int32_t numVerts, int32_t numFrames ) -> std::vector<MdlFrame> {
        auto frames = std::vector<MdlFrame>{};

        for ( size_t i{ 0 }; i < static_cast<size_t>( numFrames ); ++i ) {
            const auto rawType = read<int32_t>();

            auto frame = MdlFrame{};

            if ( rawType == 0 ) {
                frame._type = MdlFrameType::SIMPLE;

                auto pose = readPose( numVerts );
                frame._frames.push_back( std::move( pose ) );

            } else {
                frame._type = MdlFrameType::GROUP;

                const auto poses = static_cast<size_t>( read<int32_t>() );

                frame._min = read<MdlVertex>();
                frame._max = read<MdlVertex>();

                for ( size_t j{ 0 }; j < poses; ++j ) {
                    const auto interval = read<float>();
                    frame._intervals.push_back( interval );
                }

                for ( size_t j{ 0 }; j < poses; ++j ) {
                    auto pose = readPose( numVerts );
                    frame._frames.push_back( std::move( pose ) );
                }
            }

            frames.push_back( std::move( frame ) );
        }

        return frames;
    }

private:
    // NOTE: read related data.
    std::vector<std::byte> _data;
    size_t _offset{};

    // NOTE: model related data.
    MdlHeader _mdlHeader{};

    std::vector<MdlSkin> _skins{};
    std::vector<MdlTexCoord> _texCoords{};
    std::vector<MdlTriangle> _triangles{};
    std::vector<MdlFrame> _frames{};
};

}  // namespace tire
