
module;

#include <vector>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <cstddef>
#include <cstring>

export module pak : pak;

import : structs;

namespace tire {

// ============================================================================
// ============== Pak =========================================================
// ============================================================================

export struct Pak final {
public:
    explicit Pak( const std::filesystem::path& path )
        : _path{ path }
        , _pakFile{ std::ifstream{ path, std::ios::binary } }
        , _entries{}
        , _cache{} {
        //
        if ( !_pakFile.is_open() ) {
            throw std::runtime_error( std::format( "pak: cannot open file: {}", _path.string() ) );
        }

        _pakFile.seekg( 0, std::ios::end );

        const auto fileBytes{ static_cast<size_t>( _pakFile.tellg() ) };

        _pakFile.seekg( 0, std::ios::beg );

        _fileSize = fileBytes;

        if ( _fileSize < sizeof( PakHeaderRaw ) ) {
            throw std::runtime_error( std::format( "pak: short read on header: {}", _path.string() ) );
        }

        auto header = PakHeaderRaw{};

        _pakFile.read( reinterpret_cast<char*>( &header ), static_cast<std::streamsize>( sizeof( PakHeaderRaw ) ) );

        if ( !_pakFile ) {
            throw std::runtime_error( std::format( "pak: short read on header: {}", _path.string() ) );
        }

        if ( std::memcmp( header._id, pakMagic, d_pakMagicSize ) != 0 ) {
            throw std::runtime_error( std::format( "pak: bad magic, not a PAK file: {}", _path.string() ) );
        }

        const auto dirOffset{ static_cast<size_t>( header._offset ) };
        const auto dirSize{ static_cast<size_t>( header._size ) };

        parseDirectory( dirOffset, dirSize );
    }

    Pak( const Pak& rhs ) = delete;
    Pak( Pak&& rhs ) noexcept = default;
    auto operator=( const Pak& rhs ) -> Pak& = delete;
    auto operator=( Pak&& rhs ) noexcept -> Pak& = default;

    ~Pak() = default;

    [[nodiscard]]
    auto path() const -> std::filesystem::path {
        //
        return _path;
    }

    [[nodiscard]]
    auto entries() const -> std::vector<PakEntry> {
        //
        return _entries;
    }

    [[nodiscard]]
    auto getLump( std::string_view name ) -> std::optional<std::vector<std::byte>> {
        const auto key = std::string{ name };

        // Search in cache first...
        const auto cached = _cache.find( key );

        if ( cached != _cache.end() ) {
            return cached->second;
        }

        const auto entry = find( name );

        if ( !entry.has_value() ) {
            return std::nullopt;
        }

        // ...otherwise read from file.
        const auto offset{ static_cast<size_t>( entry->_offset ) };
        const auto size{ static_cast<size_t>( entry->_size ) };

        if ( ( offset + size ) > _fileSize ) {
            return std::nullopt;
        }

        auto lump = std::vector<std::byte>{};
        lump.resize( size );

        if ( size > 0 ) {
            _pakFile.seekg( static_cast<std::streamoff>( offset ) );

            _pakFile.read( reinterpret_cast<char*>( lump.data() ), static_cast<std::streamsize>( size ) );

            if ( !_pakFile ) {
                // Reset the stream state so later reads are not poisoned by this failure.
                _pakFile.clear();

                return std::nullopt;
            }
        }

        _cache.emplace( key, lump );

        return lump;
    }

private:
    [[nodiscard]]
    auto find( std::string_view name ) const -> std::optional<PakEntry> {
        const auto it{ std::ranges::find( _entries, name, &PakEntry::_name ) };

        if ( it == _entries.end() ) {
            return std::nullopt;
        }

        return *it;
    }

    // Called in constructor.
    auto parseDirectory( size_t dirOffset, size_t dirSize ) -> void {
        if ( ( dirSize % d_pakEntrySize ) != 0 ) {
            throw std::runtime_error( std::format( "pak: directory size {} is not a multiple of {}: {}", dirSize,
                                                   d_pakEntrySize, _path.string() ) );
        }

        if ( ( dirOffset + dirSize ) > _fileSize ) {
            throw std::runtime_error( std::format( "pak: truncated directory: {}", _path.string() ) );
        }

        auto dirBytes = std::vector<std::byte>{};
        dirBytes.resize( dirSize );

        if ( dirSize > 0 ) {
            _pakFile.seekg( static_cast<std::streamoff>( dirOffset ) );

            _pakFile.read( reinterpret_cast<char*>( dirBytes.data() ), static_cast<std::streamsize>( dirSize ) );

            if ( !_pakFile ) {
                throw std::runtime_error( std::format( "pak: short read on file: {}", _path.string() ) );
            }
        }

        const auto entryCount{ dirSize / d_pakEntrySize };

        _entries.reserve( entryCount );

        for ( size_t i{ 0 }; i < entryCount; ++i ) {
            auto raw = PakEntryRaw{};

            std::memcpy( &raw, dirBytes.data() + ( i * d_pakEntrySize ), sizeof( PakEntryRaw ) );

            _entries.push_back( PakEntry{ std::string{ raw._name, strnlen( raw._name, d_pakEntryNameSize ) },
                                          static_cast<std::uint32_t>( raw._offset ),
                                          static_cast<std::uint32_t>( raw._size ) } );
        }
    }

private:
    std::ifstream _pakFile{};

    std::filesystem::path _path{};

    size_t _fileSize{};

    std::vector<PakEntry> _entries{};

    // Already readed once lups cache, never flushed.
    std::unordered_map<std::string, std::vector<std::byte>> _cache{};
};

}  // namespace tire
