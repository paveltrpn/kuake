module;

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <format>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

export module collide : data;

import bspfile;
import : entities;

namespace tire {

export enum class CollideParseError {
    //
    Success = 0,
    DataTooSmall,
    BadVersion,
    TruncatedData,
    BadLumpSize,
    BadReference,
};

// ============================================================================
// ============== HullSct =====================================================
// ============================================================================

// Collision hull descriptor: one clipnode tree root plus the pre-expanded
// hull size box used for trace offsets.
export struct HullSct {
    int32_t _firstClipNode{};

    std::span<const DsClipNode> _clipNodes{};
    std::span<const DPlane> _planes{};

    std::array<float, 3> _clipMins{};
    std::array<float, 3> _clipMaxs{};
};

// ============================================================================
// ============== CollideWorld ================================================
// ============================================================================

// Minimal headless BSP read for collision: header, entity text, planes,
// clipnodes and models lumps only, no render data. Construction is
// all-or-nothing, a failed parse throws and the caller exits.
export struct CollideWorld final {
public:
    CollideWorld() = delete;

    explicit CollideWorld( std::span<const std::byte> bspData )
        : _bspData{ bspData.begin(), bspData.end() } {
        const auto parsed = parse();

        if ( !parsed.has_value() ) {
            throw std::runtime_error( getErrorMessage( parsed.error(), _bspHeader._version ) );
        }
    }

    CollideWorld( const CollideWorld& other ) = default;
    CollideWorld( CollideWorld&& other ) = default;

    auto operator=( const CollideWorld& other ) -> CollideWorld& = default;
    auto operator=( CollideWorld&& other ) -> CollideWorld& = default;

    ~CollideWorld() = default;

    // Player collision hull: hull 1 of the world model, pre-expanded by the
    // standing player box (clip_mins / clip_maxs parity).
    [[nodiscard]] auto worldHull() const -> HullSct {
        auto hull = HullSct{};
        hull._firstClipNode = _models.front()._headnode[1];
        hull._clipNodes = std::span<const DsClipNode>{ _clipNodes.data(), _clipNodes.size() };
        hull._planes = std::span<const DPlane>{ _planes.data(), _planes.size() };
        hull._clipMins = { -16.0f, -16.0f, -24.0f };
        hull._clipMaxs = { 16.0f, 16.0f, 32.0f };

        return hull;
    }

    // Raw entity lump text, NUL padded, safe to parse as whitespace.
    [[nodiscard]] auto entityText() const -> std::string_view {
        //
        return _entityText;
    }

    // Parsed entity list of the map.
    [[nodiscard]] auto entities() const -> std::vector<EntitySct> {
        //
        return parseEntities( _entityText );
    }

private:
    template <typename T>
    auto readLump( const DEntry& entry ) -> std::expected<std::vector<T>, CollideParseError> {
        if ( ( entry._offset < 0 ) || ( entry._size < 0 ) ) {
            return std::unexpected( CollideParseError::TruncatedData );
        }

        const auto offset = static_cast<size_t>( entry._offset );
        const auto size = static_cast<size_t>( entry._size );

        if ( ( offset > _bspData.size() ) || ( size > _bspData.size() - offset ) ) {
            return std::unexpected( CollideParseError::TruncatedData );
        }

        if ( ( size % sizeof( T ) ) != 0 ) {
            return std::unexpected( CollideParseError::BadLumpSize );
        }

        auto elements = std::vector<T>{};
        elements.resize( size / sizeof( T ) );

        if ( size > 0 ) {
            std::memcpy( elements.data(), _bspData.data() + offset, size );
        }

        return elements;
    }

    // Parses header, entity text, planes, clipnodes and models lumps with
    // bounds and reference checks, one bad index fails the whole parse.
    auto parse() -> std::expected<void, CollideParseError> {
        if ( _bspData.size() < sizeof( DHeader ) ) {
            return std::unexpected( CollideParseError::DataTooSmall );
        }

        // Little-endian host assumption.
        std::memcpy( &_bspHeader, _bspData.data(), sizeof( _bspHeader ) );

        if ( _bspHeader._version != d_bspVersion ) {
            return std::unexpected( CollideParseError::BadVersion );
        }

        const auto entitiesLump = readLump<std::byte>( _bspHeader._entities );

        if ( !entitiesLump.has_value() ) {
            return std::unexpected( entitiesLump.error() );
        }

        auto entityText = std::string{};
        entityText.reserve( entitiesLump.value().size() );

        for ( const auto element : entitiesLump.value() ) {
            entityText.push_back( static_cast<char>( element ) );
        }

        _entityText = std::move( entityText );

        const auto planes = readLump<DPlane>( _bspHeader._planes );

        if ( !planes.has_value() ) {
            return std::unexpected( planes.error() );
        }

        _planes = std::move( planes.value() );

        const auto clipNodes = readLump<DsClipNode>( _bspHeader._clipnodes );

        if ( !clipNodes.has_value() ) {
            return std::unexpected( clipNodes.error() );
        }

        _clipNodes = std::move( clipNodes.value() );

        const auto models = readLump<DModel>( _bspHeader._models );

        if ( !models.has_value() ) {
            return std::unexpected( models.error() );
        }

        _models = std::move( models.value() );

        if ( _models.empty() ) {
            return std::unexpected( CollideParseError::BadReference );
        }

        // Every clipnode plane reference must land inside the planes lump,
        // negative children are leaf contents and stay unchecked.
        for ( const auto& clipNode : _clipNodes ) {
            if ( ( clipNode._planeNum < 0 ) ||
                 ( static_cast<size_t>( clipNode._planeNum ) >= _planes.size() ) ) {
                return std::unexpected( CollideParseError::BadReference );
            }
        }

        // The world hull root must address a clipnode or a leaf contents.
        const auto worldRoot = _models.front()._headnode[1];

        if ( ( worldRoot >= 0 ) && ( static_cast<size_t>( worldRoot ) >= _clipNodes.size() ) ) {
            return std::unexpected( CollideParseError::BadReference );
        }

        return {};
    }

    static auto getErrorMessage( CollideParseError error, int32_t version ) -> std::string {
        switch ( error ) {
            case CollideParseError::DataTooSmall: {
                return std::format( "collide: data too small: header requires {} bytes", sizeof( DHeader ) );
            }
            case CollideParseError::BadVersion: {
                return std::format( "collide: unsupported version: {}, expected {}", version, d_bspVersion );
            }
            case CollideParseError::TruncatedData: {
                return "collide: truncated data, lump exceeds file bounds.";
            }
            case CollideParseError::BadLumpSize: {
                return "collide: lump size is not a multiple of the element size.";
            }
            case CollideParseError::BadReference: {
                return "collide: index reference out of range.";
            }
            default: {
                return "collide: unknown parsing error.";
            }
        }
    }

private:
    // Binary BSP data blob.
    std::vector<std::byte> _bspData{};

    DHeader _bspHeader{};

    std::vector<DPlane> _planes{};
    std::vector<DsClipNode> _clipNodes{};
    std::vector<DModel> _models{};

    std::string _entityText{};
};

}  // namespace tire
