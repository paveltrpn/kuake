
module;

#include <algorithm>
#include <compare>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <cstddef>
#include <cstring>

export module pak : pak;

import log;

namespace tire {

inline constexpr size_t pakMagicSize{ 4 };
inline constexpr size_t pakEntryNameSize{ 56 };
inline constexpr size_t pakEntrySize{ 64 };
inline constexpr const char* pakMagic{ "PACK" };

struct PakHeaderRaw {
    char id[pakMagicSize]{};
    std::int32_t offset{};
    std::int32_t size{};
};

struct PakEntryRaw {
    char name[pakEntryNameSize]{};
    std::int32_t offset{};
    std::int32_t size{};
};

static_assert( sizeof( PakHeaderRaw ) == pakMagicSize + sizeof( std::int32_t ) + sizeof( std::int32_t ) );
static_assert( sizeof( PakEntryRaw ) == pakEntrySize );

export struct PakEntry {
    std::string name{};
    std::uint32_t offset{};
    std::uint32_t size{};
};

// ============================================================================
// ============== Pak =========================================================
// ============================================================================

export struct Pak final {
public:
    explicit Pak( const std::filesystem::path& path )
        : _path{ path }
        , _entries{}
        , _stream{ path, std::ios::binary } {
        if ( !_stream.is_open() ) {
            throw std::runtime_error( std::format( "pak: cannot open file: {}", _path.string() ) );
        }

        auto header{ PakHeaderRaw{} };

        _stream.read( reinterpret_cast<char*>( &header ), sizeof( PakHeaderRaw ) );

        if ( !_stream ) {
            throw std::runtime_error( std::format( "pak: short read on header: {}", _path.string() ) );
        }

        if ( std::memcmp( header.id, pakMagic, pakMagicSize ) != 0 ) {
            throw std::runtime_error( std::format( "pak: bad magic, not a PAK file: {}", _path.string() ) );
        }

        // Little-endian host assumption, same as the reference LittleLong(x) x TODO.
        const auto dirOffset{ static_cast<size_t>( header.offset ) };
        const auto dirSize{ static_cast<size_t>( header.size ) };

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

    [[nodiscard]] auto find( std::string_view name ) const -> std::optional<PakEntry> {
        const auto it{ std::ranges::find( _entries, name, &PakEntry::name ) };

        if ( it == _entries.end() ) {
            return std::nullopt;
        }

        return *it;
    }

    auto read( const PakEntry& entry ) -> std::vector<std::byte> {
        const auto fileBytes{ fileSize() };
        const auto offset{ static_cast<std::uintmax_t>( entry.offset ) };
        const auto length{ static_cast<std::uintmax_t>( entry.size ) };

        if ( ( offset + length ) > fileBytes ) {
            throw std::runtime_error( std::format( "pak: entry out of bounds: {} in {}", entry.name, _path.string() ) );
        }

        _stream.clear();
        _stream.seekg( static_cast<std::streamoff>( offset ), std::ios::beg );

        if ( !_stream ) {
            throw std::runtime_error( std::format( "pak: seek failed: {} in {}", entry.name, _path.string() ) );
        }

        auto content{ std::vector<std::byte>( length ) };

        if ( length > 0 ) {
            _stream.read( reinterpret_cast<char*>( content.data() ), static_cast<std::streamsize>( length ) );

            if ( !_stream ) {
                throw std::runtime_error(
                    std::format( "pak: short read on entry: {} in {}", entry.name, _path.string() ) );
            }
        }

        return content;
    }

    auto extract( const PakEntry& entry, const std::filesystem::path& destDir ) -> void {
        log::notice()( "{}", entry.name );

        const auto filepath{ destDir / entry.name };
        const auto dirpath{ filepath.parent_path() };

        if ( !std::filesystem::exists( dirpath ) ) {
            std::filesystem::create_directories( dirpath );
        }

        const auto content{ read( entry ) };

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
    auto parseDirectory( size_t dirOffset, size_t dirSize ) -> void {
        if ( ( dirSize % pakEntrySize ) != 0 ) {
            throw std::runtime_error( std::format( "pak: directory size {} is not a multiple of {}: {}", dirSize,
                                                   pakEntrySize, _path.string() ) );
        }

        if ( ( dirOffset + dirSize ) > fileSize() ) {
            throw std::runtime_error( std::format( "pak: truncated directory: {}", _path.string() ) );
        }

        const auto entryCount{ dirSize / pakEntrySize };

        _entries.reserve( entryCount );

        _stream.clear();
        _stream.seekg( static_cast<std::streamoff>( dirOffset ), std::ios::beg );

        if ( !_stream ) {
            throw std::runtime_error( std::format( "pak: seek to directory failed: {}", _path.string() ) );
        }

        for ( size_t i{ 0 }; i < entryCount; ++i ) {
            auto raw{ PakEntryRaw{} };

            _stream.read( reinterpret_cast<char*>( &raw ), sizeof( PakEntryRaw ) );

            if ( !_stream ) {
                throw std::runtime_error(
                    std::format( "pak: short read on directory entry {}: {}", i, _path.string() ) );
            }

            _entries.push_back( PakEntry{ std::string{ raw.name, strnlen( raw.name, pakEntryNameSize ) },
                                          static_cast<std::uint32_t>( raw.offset ),
                                          static_cast<std::uint32_t>( raw.size ) } );
        }
    }

    [[nodiscard]] auto fileSize() const -> std::uintmax_t {
        auto ec{ std::error_code{} };
        const auto size{ std::filesystem::file_size( _path, ec ) };

        if ( ec ) {
            throw std::runtime_error(
                std::format( "pak: cannot get file size: {} ({})", _path.string(), ec.message() ) );
        }

        return size;
    }

private:
    std::filesystem::path _path{};
    std::vector<PakEntry> _entries{};
    std::ifstream _stream{};
};

}  // namespace tire
