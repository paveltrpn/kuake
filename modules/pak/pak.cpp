
module;

#include <vector>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <print>
#include <string_view>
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
        , _data{}
        , _entries{} {
        auto stream{ std::ifstream{ path, std::ios::binary } };

        if ( !stream.is_open() ) {
            throw std::runtime_error( std::format( "pak: cannot open file: {}", _path.string() ) );
        }

        stream.seekg( 0, std::ios::end );

        const auto fileBytes{ static_cast<size_t>( stream.tellg() ) };

        stream.seekg( 0, std::ios::beg );

        _data.resize( fileBytes );

        if ( fileBytes > 0 ) {
            stream.read( reinterpret_cast<char*>( _data.data() ), static_cast<std::streamsize>( fileBytes ) );

            if ( !stream ) {
                throw std::runtime_error( std::format( "pak: short read on file: {}", _path.string() ) );
            }
        }

        if ( _data.size() < sizeof( PakHeaderRaw ) ) {
            throw std::runtime_error( std::format( "pak: short read on header: {}", _path.string() ) );
        }

        if ( std::memcmp( _data.data(), pakMagic, pakMagicSize ) != 0 ) {
            throw std::runtime_error( std::format( "pak: bad magic, not a PAK file: {}", _path.string() ) );
        }

        auto header{ PakHeaderRaw{} };

        std::memcpy( &header, _data.data(), sizeof( PakHeaderRaw ) );

        // Little-endian host assumption, same as the reference LittleLong(x) x TODO.
        const auto dirOffset{ static_cast<size_t>( header._offset ) };
        const auto dirSize{ static_cast<size_t>( header._size ) };

        parseDirectory( dirOffset, dirSize );
    }

    Pak( const Pak& rhs ) = delete;
    Pak( Pak&& rhs ) = default;
    auto operator=( const Pak& rhs ) -> Pak& = delete;
    auto operator=( Pak&& rhs ) -> Pak& = default;

    ~Pak() = default;

    [[nodiscard]] auto path() const -> std::filesystem::path {
        //
        return _path;
    }

    [[nodiscard]] auto entries() const -> std::vector<PakEntry> {
        //
        return _entries;
    }

    [[nodiscard]] auto get( std::string_view name ) const -> std::optional<std::vector<std::byte>> {
        const auto entry = find( name );

        if ( !entry.has_value() ) {
            return std::nullopt;
        }

        return slice( entry->_offset, entry->_size );
    }

    auto extract( const PakEntry& entry, const std::filesystem::path& destDir ) -> void {
        std::print( "{}\n", entry._name );

        const auto filepath{ destDir / entry._name };
        const auto dirpath{ filepath.parent_path() };

        if ( !std::filesystem::exists( dirpath ) ) {
            std::filesystem::create_directories( dirpath );
        }

        const auto content{ slice( entry._offset, entry._size ) };

        auto out{ std::ofstream{ filepath, std::ios::binary } };

        if ( !out.is_open() ) {
            throw std::runtime_error( std::format( "pak: cannot open output file: {}", filepath.string() ) );
        }

        if ( !content.empty() ) {
            out.write( reinterpret_cast<const char*>( content.data() ),
                       static_cast<std::streamsize>( content.size() ) );

            if ( !out ) {
                throw std::runtime_error( std::format( "pak: short write: {}", filepath.string() ) );
            }
        }
    }

    auto extractAll( const std::filesystem::path& destDir ) -> void {
        const auto all{ entries() };

        for ( const auto& entry : all ) {
            extract( entry, destDir );
        }
    }

private:
    [[nodiscard]] auto find( std::string_view name ) const -> std::optional<PakEntry> {
        const auto it{ std::ranges::find( _entries, name, &PakEntry::_name ) };

        if ( it == _entries.end() ) {
            return std::nullopt;
        }

        return *it;
    }

    auto parseDirectory( size_t dirOffset, size_t dirSize ) -> void {
        if ( ( dirSize % pakEntrySize ) != 0 ) {
            throw std::runtime_error( std::format( "pak: directory size {} is not a multiple of {}: {}", dirSize,
                                                   pakEntrySize, _path.string() ) );
        }

        if ( ( dirOffset + dirSize ) > _data.size() ) {
            throw std::runtime_error( std::format( "pak: truncated directory: {}", _path.string() ) );
        }

        const auto entryCount{ dirSize / pakEntrySize };

        _entries.reserve( entryCount );

        for ( size_t i{ 0 }; i < entryCount; ++i ) {
            auto raw{ PakEntryRaw{} };

            std::memcpy( &raw, _data.data() + dirOffset + ( i * pakEntrySize ), sizeof( PakEntryRaw ) );

            _entries.push_back( PakEntry{ std::string{ raw._name, strnlen( raw._name, pakEntryNameSize ) },
                                          static_cast<std::uint32_t>( raw._offset ),
                                          static_cast<std::uint32_t>( raw._size ) } );
        }
    }

    [[nodiscard]] auto slice( size_t offset, size_t length ) const -> std::vector<std::byte> {
        if ( ( offset + length ) > _data.size() ) {
            throw std::runtime_error(
                std::format( "pak: entry out of bounds: offset {} size {} in {}", offset, length, _path.string() ) );
        }

        return std::vector<std::byte>( _data.begin() + static_cast<std::ptrdiff_t>( offset ),
                                       _data.begin() + static_cast<std::ptrdiff_t>( offset + length ) );
    }

private:
    std::filesystem::path _path{};

    std::vector<std::byte> _data{};
    std::vector<PakEntry> _entries{};
};

}  // namespace tire
