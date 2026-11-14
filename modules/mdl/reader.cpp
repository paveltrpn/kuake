
module;

#include <type_traits>
#include <vector>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <stdexcept>
#include <string_view>
#include <utility>

export module mdl : reader;

import : structs;

namespace tire {

// ============================================================================
// ============== MdlReader ===================================================
// ============================================================================

// Sequential blob reader over mdl byte data, every read is bounds-checked and
// throws std::runtime_error with needed bytes, offset and available count on
// truncation. Reads use std::memcpy with a little-endian host assumption,
// same as the reference LittleLong(x) TODO.
struct MdlReader final {
public:
    MdlReader( std::vector<std::byte> data );

    MdlReader( const MdlReader& other ) = delete;
    MdlReader( MdlReader&& other ) = delete;

    auto operator=( const MdlReader& other ) -> MdlReader& = delete;
    auto operator=( MdlReader&& other ) -> MdlReader& = delete;

    ~MdlReader() = default;

    // DEAR AGENT: introduce a concept for this.
    template <typename T>
    auto read() -> T {
        require( sizeof( T ), "read" );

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
            auto vertex{ MdlVertex{} };
            std::memcpy( &vertex, _data.data() + _offset, sizeof( vertex ) );
            _offset += sizeof( vertex );
            return vertex;
        } else if constexpr ( std::is_same_v<T, std::array<char, mdlNameSize>> ) {
            auto name{ std::array<char, mdlNameSize>{} };
            std::memcpy( name.data(), _data.data() + _offset, mdlNameSize );
            _offset += mdlNameSize;
            return name;
        } else {
            static_assert( false, "mdl read: unsupported type" );
        }
    }

    auto read( size_t count ) -> std::vector<std::byte> {
        require( count, "read" );

        auto bytes{ std::vector<std::byte>( count ) };

        if ( count > 0 ) {
            std::memcpy( bytes.data(), _data.data() + _offset, count );
        }

        _offset += count;

        return bytes;
    }

    auto skip( size_t count, std::string_view section ) -> void;

    [[nodiscard]] auto offset() const -> size_t;

private:
    auto require( size_t count, std::string_view section ) const -> void;

private:
    std::vector<std::byte> _data;
    size_t _offset{};
};

MdlReader::MdlReader( std::vector<std::byte> data )
    : _data{ std::move( data ) }
    , _offset{} {
}

auto MdlReader::require( size_t count, std::string_view section ) const -> void {
    if ( ( _offset + count ) > _data.size() ) {
        throw std::runtime_error( std::format( "mdl: truncated {}: {} bytes needed at offset {}, {} available", section,
                                               count, _offset, _data.size() - _offset ) );
    }
}

auto MdlReader::skip( size_t count, std::string_view section ) -> void {
    require( count, section );

    _offset += count;
}

[[nodiscard]] auto MdlReader::offset() const -> size_t {
    //
    return _offset;
}

// Parses numSkins skin entries, each a single skinWidth * skinHeight
// palette-index image or an animated group of images with cumulative end-time
// intervals.
auto parseSkins( MdlReader& reader, int32_t numSkins, int32_t skinWidth, int32_t skinHeight ) -> std::vector<MdlSkin> {
    auto skins{ std::vector<MdlSkin>{} };

    const auto imageSize{ static_cast<size_t>( skinWidth ) * static_cast<size_t>( skinHeight ) };

    for ( size_t i{ 0 }; i < static_cast<size_t>( numSkins ); ++i ) {
        const auto rawType{ reader.read<int32_t>() };

        auto skin{ MdlSkin{} };

        if ( rawType == 0 ) {
            skin._type = MdlSkinType::SINGLE;

            skin._images.push_back( reader.read( imageSize ) );
        } else {
            skin._type = MdlSkinType::GROUP;

            const auto count{ reader.read<int32_t>() };

            if ( count < 1 ) {
                throw std::runtime_error(
                    std::format( "mdl: skin group {} has {} images, at least 1 required", i, count ) );
            }

            const auto images{ static_cast<size_t>( count ) };

            for ( size_t j{ 0 }; j < images; ++j ) {
                skin._intervals.push_back( reader.read<float>() );
            }

            for ( size_t j{ 0 }; j < images; ++j ) {
                skin._images.push_back( reader.read( imageSize ) );
            }
        }

        skins.push_back( std::move( skin ) );
    }

    return skins;
}

// Parses numVerts texture coordinates, 12 bytes each.
auto parseTexCoords( MdlReader& reader, int32_t numVerts ) -> std::vector<MdlTexCoord> {
    auto texCoords{ std::vector<MdlTexCoord>{} };

    for ( size_t i{ 0 }; i < static_cast<size_t>( numVerts ); ++i ) {
        auto texCoord{ MdlTexCoord{} };

        texCoord._onseam = reader.read<int32_t>();
        texCoord._s = reader.read<int32_t>();
        texCoord._t = reader.read<int32_t>();

        texCoords.push_back( texCoord );
    }

    return texCoords;
}

// Parses numTris triangles, 16 bytes each.
auto parseTriangles( MdlReader& reader, int32_t numTris ) -> std::vector<MdlTriangle> {
    auto triangles{ std::vector<MdlTriangle>{} };

    for ( size_t i{ 0 }; i < static_cast<size_t>( numTris ); ++i ) {
        auto triangle{ MdlTriangle{} };

        triangle._facesFront = reader.read<int32_t>();
        triangle._vertex[0] = reader.read<int32_t>();
        triangle._vertex[1] = reader.read<int32_t>();
        triangle._vertex[2] = reader.read<int32_t>();

        triangles.push_back( triangle );
    }

    return triangles;
}

// Reads one pose: bbox min and max, name and numVerts packed vertices,
// 4 bytes each.
auto readPose( MdlReader& reader, int32_t numVerts ) -> MdlSimpleFrame {
    const auto bboxMin{ reader.read<MdlVertex>() };
    const auto bboxMax{ reader.read<MdlVertex>() };
    const auto name{ reader.read<std::array<char, mdlNameSize>>() };

    auto verts{ std::vector<MdlVertex>{} };

    for ( size_t i{ 0 }; i < static_cast<size_t>( numVerts ); ++i ) {
        verts.push_back( reader.read<MdlVertex>() );
    }

    return MdlSimpleFrame{ bboxMin, bboxMax, name, std::move( verts ) };
}

// Parses numFrames frame entries, each a single pose or an animated group of
// poses with cumulative end-time intervals, group subframes carry no type
// field of their own.
auto parseFrames( MdlReader& reader, int32_t numVerts, int32_t numFrames ) -> std::vector<MdlFrame> {
    auto frames{ std::vector<MdlFrame>{} };

    for ( size_t i{ 0 }; i < static_cast<size_t>( numFrames ); ++i ) {
        const auto rawType{ reader.read<int32_t>() };

        auto frame{ MdlFrame{} };

        if ( rawType == 0 ) {
            frame._type = MdlFrameType::SIMPLE;

            frame._frames.push_back( readPose( reader, numVerts ) );
        } else {
            frame._type = MdlFrameType::GROUP;

            const auto count{ reader.read<int32_t>() };

            if ( count < 1 ) {
                throw std::runtime_error(
                    std::format( "mdl: frame group {} has {} poses, at least 1 required", i, count ) );
            }

            const auto poses{ static_cast<size_t>( count ) };

            frame._min = reader.read<MdlVertex>();
            frame._max = reader.read<MdlVertex>();

            for ( size_t j{ 0 }; j < poses; ++j ) {
                frame._intervals.push_back( reader.read<float>() );
            }

            for ( size_t j{ 0 }; j < poses; ++j ) {
                frame._frames.push_back( readPose( reader, numVerts ) );
            }
        }

        frames.push_back( std::move( frame ) );
    }

    return frames;
}

}  // namespace tire
