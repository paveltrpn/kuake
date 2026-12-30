// NOLINTBEGIN(cppcoreguidelines-pro-type-union-access)
module;

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

export module progdat : progdat;

import common;
import log;

import : progdef;

namespace tire {

constexpr auto d_progsVersionOld = uint32_t{ 3 };
constexpr auto d_progsVersionStandard = uint32_t{ 6 };
constexpr auto d_progsVersionExtended = uint32_t{ 7 };
constexpr auto d_progsCrc = uint32_t{ 5927 };

// ============================================================================
// ============== ProgData ====================================================
// ============================================================================

export struct ProgData final {
public:
    explicit ProgData( std::vector<std::byte> progsBytes )
        : _bytes{ std::move( progsBytes ) }
        , _header{}
        , _statements{}
        , _functions{}
        , _stringStorage{}
        , _strings{}
        , _fieldVars{}
        , _globalVars{}
        , _globals{}
        , _globalsTyped{} {
        //

        exception::require( ( _bytes.size() >= sizeof( QCVMHeaderSct ) ), [&] {
            return std::format( "progdata: progs.dat is {} bytes long, expected at least {} bytes of header",
                                _bytes.size(), sizeof( QCVMHeaderSct ) );
        } );

        const auto* header = reinterpret_cast<const QCVMHeaderSct*>( _bytes.data() );

        _header._version = toLittle32( header->_version );
        _header._crc = toLittle32( header->_crc );
        _header._ofsStatements = toLittle32( header->_ofsStatements );
        _header._numStatements = toLittle32( header->_numStatements );
        _header._ofsGlobalVars = toLittle32( header->_ofsGlobalVars );
        _header._numGlobalVars = toLittle32( header->_numGlobalVars );
        _header._ofsFieldVars = toLittle32( header->_ofsFieldVars );
        _header._numFieldVars = toLittle32( header->_numFieldVars );
        _header._ofsFunctions = toLittle32( header->_ofsFunctions );
        _header._numFunctions = toLittle32( header->_numFunctions );
        _header._ofsStrings = toLittle32( header->_ofsStrings );
        _header._lenStrings = toLittle32( header->_lenStrings );
        _header._ofsGlobals = toLittle32( header->_ofsGlobals );
        _header._numGlobals = toLittle32( header->_numGlobals );
        _header._numEntityFields = toLittle32( header->_numEntityFields );

        log::info( "current prog.dat had {} entity fields.", _header._numEntityFields );

        exception::require( ( _header._version != d_progsVersionOld ), [&] {
            return std::format( "progs.dat version {} is too old, expected {}", _header._version,
                                d_progsVersionStandard );
        } );

        exception::require( ( _header._version != d_progsVersionExtended ), [&] {
            return std::format( "progs.dat version {} is too new, expected {}", _header._version,
                                d_progsVersionStandard );
        } );

        exception::require( ( _header._version == d_progsVersionStandard ), [&] {
            return std::format( "unsupported progs.dat version {}, expected {}", _header._version,
                                d_progsVersionStandard );
        } );

        exception::require( ( _header._crc == d_progsCrc ), [&] {
            return std::format( "unsupported progs.dat CRC {}, expected {}", _header._crc, d_progsCrc );
        } );

        exception::require( ( _header._numEntityFields != 0 ), [&] { return "progs.dat declares no entity fields"; } );

        exception::require(
            ( static_cast<size_t>( _header._numGlobals ) * sizeof( uint32_t ) >= sizeof( globalvars_t ) ),
            [&] { return "progs.dat global variables storage is smaller than globalvars_t"; } );

        exception::require(
            ( static_cast<size_t>( _header._numEntityFields ) * sizeof( uint32_t ) >= sizeof( entvars_t ) ),
            [&] { return " progs.dat entity fields storage is smaller than entvars_t"; } );

        exception::require( ( _header._lenStrings != 0 ), [&] { return "progs.dat string storage is empty"; } );

        // Check range halper lambda.
        const auto rangeValid = []( size_t offset, size_t count, size_t stride, size_t size ) -> bool {
            if ( offset > size ) {
                return false;
            }

            return count <= ( size - offset ) / stride;
        };

        exception::require(
            ( rangeValid( _header._ofsStatements, _header._numStatements, sizeof( QCVMStatementSct ), _bytes.size() ) ),
            [&] { return "progs.dat section range is out of bounds"; } );

        exception::require(
            ( rangeValid( _header._ofsFunctions, _header._numFunctions, sizeof( QCVMFunctionSct ), _bytes.size() ) ),
            [&] { return "progs.dat section range is out of bounds"; } );

        exception::require( ( rangeValid( _header._ofsStrings, _header._lenStrings, sizeof( char ), _bytes.size() ) ),
                            [&] { return "progs.dat section range is out of bounds"; } );

        exception::require(
            ( rangeValid( _header._ofsFieldVars, _header._numFieldVars, sizeof( QCVMVarSct ), _bytes.size() ) ),
            [&] { return "progs.dat section range is out of bounds"; } );

        exception::require(
            ( rangeValid( _header._ofsGlobalVars, _header._numGlobalVars, sizeof( QCVMVarSct ), _bytes.size() ) ),
            [&] { return "progs.dat section range is out of bounds"; } );

        exception::require(
            ( rangeValid( _header._ofsGlobals, _header._numGlobals, sizeof( QCVMGlobal ), _bytes.size() ) ),
            [&] { return "progs.dat section range is out of bounds"; } );

        _statements = std::span<QCVMStatementSct>{
            reinterpret_cast<QCVMStatementSct*>( _bytes.data() + _header._ofsStatements ), _header._numStatements };

        _functions = std::span<QCVMFunctionSct>{
            reinterpret_cast<QCVMFunctionSct*>( _bytes.data() + _header._ofsFunctions ), _header._numFunctions };
        const auto* stringsBegin = reinterpret_cast<const char*>( _bytes.data() + _header._ofsStrings );
        _stringStorage.assign( stringsBegin, stringsBegin + _header._lenStrings );
        _strings = std::span<char>{ _stringStorage };
        _fieldVars = std::span<QCVMVarSct>{ reinterpret_cast<QCVMVarSct*>( _bytes.data() + _header._ofsFieldVars ),
                                            _header._numFieldVars };
        _globalVars = std::span<QCVMVarSct>{ reinterpret_cast<QCVMVarSct*>( _bytes.data() + _header._ofsGlobalVars ),
                                             _header._numGlobalVars };
        _globals = std::span<QCVMGlobal>{ reinterpret_cast<QCVMGlobal*>( _bytes.data() + _header._ofsGlobals ),
                                          _header._numGlobals };

        for ( size_t i{}; i < _statements.size(); ++i ) {
            _statements[i]._opcode = toLittle16( _statements[i]._opcode );
            _statements[i]._vars[0] =
                static_cast<int16_t>( toLittle16( static_cast<uint16_t>( _statements[i]._vars[0] ) ) );
            _statements[i]._vars[1] =
                static_cast<int16_t>( toLittle16( static_cast<uint16_t>( _statements[i]._vars[1] ) ) );
            _statements[i]._vars[2] =
                static_cast<int16_t>( toLittle16( static_cast<uint16_t>( _statements[i]._vars[2] ) ) );
        }

        for ( size_t i{}; i < _functions.size(); ++i ) {
            _functions[i]._firstStatement =
                static_cast<int32_t>( toLittle32( static_cast<uint32_t>( _functions[i]._firstStatement ) ) );
            _functions[i]._firstParm =
                static_cast<int32_t>( toLittle32( static_cast<uint32_t>( _functions[i]._firstParm ) ) );
            _functions[i]._numLocals =
                static_cast<int32_t>( toLittle32( static_cast<uint32_t>( _functions[i]._numLocals ) ) );
            _functions[i]._profile =
                static_cast<int32_t>( toLittle32( static_cast<uint32_t>( _functions[i]._profile ) ) );
            _functions[i]._ofsName =
                static_cast<int32_t>( toLittle32( static_cast<uint32_t>( _functions[i]._ofsName ) ) );
            _functions[i]._ofsFilename =
                static_cast<int32_t>( toLittle32( static_cast<uint32_t>( _functions[i]._ofsFilename ) ) );
            _functions[i]._numParms =
                static_cast<int32_t>( toLittle32( static_cast<uint32_t>( _functions[i]._numParms ) ) );
        }

        for ( size_t i{}; i < _fieldVars.size(); ++i ) {
            _fieldVars[i]._type = toLittle16( _fieldVars[i]._type );
            _fieldVars[i]._ofs = toLittle16( _fieldVars[i]._ofs );
            _fieldVars[i]._name = static_cast<int32_t>( toLittle32( static_cast<uint32_t>( _fieldVars[i]._name ) ) );
        }

        for ( size_t i{}; i < _globalVars.size(); ++i ) {
            _globalVars[i]._type = toLittle16( _globalVars[i]._type );
            _globalVars[i]._ofs = toLittle16( _globalVars[i]._ofs );
            _globalVars[i]._name = static_cast<int32_t>( toLittle32( static_cast<uint32_t>( _globalVars[i]._name ) ) );
        }

        for ( size_t i{}; i < _globals.size(); ++i ) {
            _globals[i]._ui = toLittle32( _globals[i]._ui );
        }

        _globalsTyped = reinterpret_cast<globalvars_t*>( _globals.data() );
    }

    ProgData( const ProgData& rhs ) = delete;
    ProgData( ProgData&& rhs ) = delete;

    auto operator=( const ProgData& rhs ) -> ProgData& = delete;
    auto operator=( ProgData&& rhs ) -> ProgData& = delete;

    ~ProgData() = default;

    [[nodiscard]]
    auto header() const -> QCVMHeaderSct {
        //
        return _header;
    }

    [[nodiscard]]
    auto bytes() const -> std::span<const std::byte> {
        //
        return _bytes;
    }

    auto statements() -> std::span<QCVMStatementSct> {
        //
        return _statements;
    }

    [[nodiscard]]
    auto statements() const -> std::span<const QCVMStatementSct> {
        //
        return _statements;
    }

    auto functions() -> std::span<QCVMFunctionSct> {
        //
        return _functions;
    }

    [[nodiscard]]
    auto functions() const -> std::span<const QCVMFunctionSct> {
        //
        return _functions;
    }

    auto strings() -> std::span<char> {
        //
        return _strings;
    }

    [[nodiscard]]
    auto strings() const -> std::span<const char> {
        //
        return _strings;
    }

    auto fieldVars() -> std::span<QCVMVarSct> {
        //
        return _fieldVars;
    }

    [[nodiscard]]
    auto fieldVars() const -> std::span<const QCVMVarSct> {
        //
        return _fieldVars;
    }

    auto globalVars() -> std::span<QCVMVarSct> {
        //
        return _globalVars;
    }

    [[nodiscard]]
    auto globalVars() const -> std::span<const QCVMVarSct> {
        //
        return _globalVars;
    }

    auto globals() -> std::span<QCVMGlobal> {
        //
        return _globals;
    }

    [[nodiscard]]
    auto globals() const -> std::span<const QCVMGlobal> {
        //
        return _globals;
    }

    auto globalsTyped() -> globalvars_t* {
        //
        return _globalsTyped;
    }

    [[nodiscard]]
    auto globalsTyped() const -> const globalvars_t* {
        //
        return _globalsTyped;
    }

    [[nodiscard]]
    auto numEntityFields() const -> uint32_t {
        //
        return _header._numEntityFields;
    }

    [[nodiscard]]
    auto string( int32_t offset ) const -> std::optional<std::string_view> {
        if ( offset < 0 || static_cast<size_t>( offset ) >= _strings.size() ) {
            return std::nullopt;
        }

        const auto* begin = _strings.data() + offset;
        const auto* end = _strings.data() + _strings.size();

        const auto* terminator = std::find( begin, end, '\0' );
        if ( terminator == end ) {
            return std::nullopt;
        }

        return std::string_view{ begin, static_cast<size_t>( terminator - begin ) };
    }

    [[nodiscard]]
    auto findStringOffset( std::string_view name ) const -> std::optional<int32_t> {
        for ( size_t offset{}; offset < _strings.size(); ++offset ) {
            if ( ( offset > 0 ) && ( _strings[offset - 1] != '\0' ) ) {
                continue;
            }

            const auto candidate = string( static_cast<int32_t>( offset ) );
            if ( candidate.has_value() && ( name == candidate.value() ) ) {
                return static_cast<int32_t>( offset );
            }
        }

        return std::nullopt;
    }

    auto storeString( std::string_view value ) -> std::optional<int32_t> {
        const auto existing = findStringOffset( value );
        if ( existing.has_value() ) {
            return existing;
        }

        const auto maxSize = static_cast<size_t>( std::numeric_limits<int32_t>::max() );
        const auto offset = _stringStorage.size();
        if ( offset >= maxSize || value.size() >= maxSize - offset ) {
            return std::nullopt;
        }

        _stringStorage.insert( _stringStorage.end(), value.begin(), value.end() );
        _stringStorage.push_back( '\0' );
        _strings = std::span<char>{ _stringStorage };

        return static_cast<int32_t>( offset );
    }

private:
    std::vector<std::byte> _bytes{};

    QCVMHeaderSct _header{};

    std::span<QCVMStatementSct> _statements{};
    std::span<QCVMFunctionSct> _functions{};

    std::vector<char> _stringStorage{};
    std::span<char> _strings{};

    std::span<QCVMVarSct> _fieldVars{};
    std::span<QCVMVarSct> _globalVars{};

    // Плоский массив 32-битных слов (eval_t — float, int, string offset, function index,
    // edict offset или три float подряд для vector). Туда попадают глобальные переменные,
    // константы и параметры/возвраты функций.
    std::span<QCVMGlobal> _globals{};
    globalvars_t* _globalsTyped{};
};

}  // namespace tire
// NOLINTEND(cppcoreguidelines-pro-type-union-access)
