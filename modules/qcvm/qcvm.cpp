// Portions of this code is related to erysdren QCVM library (https://github.com/erysdren/QCVM).
module;

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>

export module qcvm : qcvm;

import : qcvmdef;

namespace tire {

constexpr auto d_emptyTempstring = std::array{ '\0' };

export auto resultString( int32_t r ) -> const char* {
    if ( r < 0 || r >= static_cast<int32_t>( ResultCodesEnum::QCVM_NUM_RESULT_CODES ) ) {
        return d_resultStrings[static_cast<size_t>( ResultCodesEnum::QCVM_INVALID_RESULT_CODE )];
    }

    return d_resultStrings[static_cast<size_t>( r )];
}

// ============================================================================
// ============== QCVM ========================================================
// ============================================================================

export struct QCVM final {
public:
    QCVM() = default;

    QCVM( const QCVM& rhs ) = delete;
    QCVM( QCVM&& rhs ) noexcept = default;

    auto operator=( const QCVM& rhs ) -> QCVM& = delete;
    auto operator=( QCVM&& rhs ) noexcept -> QCVM& = default;

    ~QCVM() = default;

    auto init() -> ResultCodesEnum {
        if ( !_progs || !_lenProgs ) {
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        const auto* header = reinterpret_cast<const QCVMHeaderSct*>( _progs );

        _header._version = little32( header->_version );
        _header._crc = little32( header->_crc );
        _header._ofsStatements = little32( header->_ofsStatements );
        _header._numStatements = little32( header->_numStatements );
        _header._ofsGlobalVars = little32( header->_ofsGlobalVars );
        _header._numGlobalVars = little32( header->_numGlobalVars );
        _header._ofsFieldVars = little32( header->_ofsFieldVars );
        _header._numFieldVars = little32( header->_numFieldVars );
        _header._ofsFunctions = little32( header->_ofsFunctions );
        _header._numFunctions = little32( header->_numFunctions );
        _header._ofsStrings = little32( header->_ofsStrings );
        _header._lenStrings = little32( header->_lenStrings );
        _header._ofsGlobals = little32( header->_ofsGlobals );
        _header._numGlobals = little32( header->_numGlobals );
        _header._numEntityFields = little32( header->_numEntityFields );

        if ( _header._version == d_progsVersionOld ) {
            return ResultCodesEnum::QCVM_UNSUPPORTED_VERSION;
        } else if ( _header._version == d_progsVersionExtended ) {
            return ResultCodesEnum::QCVM_UNSUPPORTED_VERSION;
        } else if ( _header._version != d_progsVersionStandard ) {
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        if ( !_entities ) {
            return ResultCodesEnum::QCVM_NO_ENTITIES;
        }

        if ( _tempstrings ) {
            _tempstrings[0] = '\0';
            _tempstringsPtr = _tempstrings + 1;
        } else {
            _tempstrings = const_cast<char*>( d_emptyTempstring.data() );
            _tempstringsPtr = _tempstrings;
            _lenTempstrings = 1;
        }

        _numStatements = _header._numStatements;
        _statements =
            reinterpret_cast<QCVMStatementSct*>( reinterpret_cast<uint8_t*>( _progs ) + _header._ofsStatements );

        for ( size_t i{}; i < _numStatements; ++i ) {
            _statements[i]._opcode = little16( _statements[i]._opcode );
            _statements[i]._vars[0] =
                static_cast<int16_t>( little16( static_cast<uint16_t>( _statements[i]._vars[0] ) ) );
            _statements[i]._vars[1] =
                static_cast<int16_t>( little16( static_cast<uint16_t>( _statements[i]._vars[1] ) ) );
            _statements[i]._vars[2] =
                static_cast<int16_t>( little16( static_cast<uint16_t>( _statements[i]._vars[2] ) ) );
        }

        _numFunctions = _header._numFunctions;
        _functions = reinterpret_cast<QCVMFunctionSct*>( reinterpret_cast<uint8_t*>( _progs ) + _header._ofsFunctions );

        for ( size_t i{}; i < _numFunctions; ++i ) {
            _functions[i]._firstStatement =
                static_cast<int32_t>( little32( static_cast<uint32_t>( _functions[i]._firstStatement ) ) );
            _functions[i]._firstParm =
                static_cast<int32_t>( little32( static_cast<uint32_t>( _functions[i]._firstParm ) ) );
            _functions[i]._numLocals =
                static_cast<int32_t>( little32( static_cast<uint32_t>( _functions[i]._numLocals ) ) );
            _functions[i]._profile =
                static_cast<int32_t>( little32( static_cast<uint32_t>( _functions[i]._profile ) ) );
            _functions[i]._ofsName =
                static_cast<int32_t>( little32( static_cast<uint32_t>( _functions[i]._ofsName ) ) );
            _functions[i]._ofsFilename =
                static_cast<int32_t>( little32( static_cast<uint32_t>( _functions[i]._ofsFilename ) ) );
            _functions[i]._numParms =
                static_cast<int32_t>( little32( static_cast<uint32_t>( _functions[i]._numParms ) ) );
        }

        _lenStrings = _header._lenStrings;
        _strings = reinterpret_cast<char*>( reinterpret_cast<uint8_t*>( _progs ) + _header._ofsStrings );

        _numFieldVars = _header._numFieldVars;
        _fieldVars = reinterpret_cast<QCVMVarSct*>( reinterpret_cast<uint8_t*>( _progs ) + _header._ofsFieldVars );

        for ( size_t i{}; i < _numFieldVars; ++i ) {
            _fieldVars[i]._type = little16( _fieldVars[i]._type );
            _fieldVars[i]._ofs = little16( _fieldVars[i]._ofs );
            _fieldVars[i]._name = static_cast<int32_t>( little32( static_cast<uint32_t>( _fieldVars[i]._name ) ) );
        }

        _numGlobalVars = _header._numGlobalVars;
        _globalVars = reinterpret_cast<QCVMVarSct*>( reinterpret_cast<uint8_t*>( _progs ) + _header._ofsGlobalVars );

        for ( size_t i{}; i < _numGlobalVars; ++i ) {
            _globalVars[i]._type = little16( _globalVars[i]._type );
            _globalVars[i]._ofs = little16( _globalVars[i]._ofs );
            _globalVars[i]._name = static_cast<int32_t>( little32( static_cast<uint32_t>( _globalVars[i]._name ) ) );
        }

        _numGlobals = _header._numGlobals;
        _globals = reinterpret_cast<QCVMGlobal*>( reinterpret_cast<uint8_t*>( _progs ) + _header._ofsGlobals );

        for ( size_t i{}; i < _numGlobals; ++i ) {
            _globals[i]._ui = little32( _globals[i]._ui );
        }

        _stackDepth = 0;
        _localStackUsed = 0;

        return ResultCodesEnum::QCVM_OK;
    }

    auto queryEntityInfo( size_t* numFields, size_t* size ) -> ResultCodesEnum {
        if ( !_progs ) {
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        const auto* header = reinterpret_cast<const QCVMHeaderSct*>( _progs );

        if ( numFields ) {
            *numFields = static_cast<size_t>( little32( header->_numEntityFields ) );
        }

        if ( size ) {
            *size = static_cast<size_t>( little32( header->_numEntityFields ) ) * 4;
        }

        return ResultCodesEnum::QCVM_OK;
    }

    auto load( const char* name ) -> ResultCodesEnum {
        if ( !name ) {
            return ResultCodesEnum::QCVM_NULL_POINTER;
        }

        auto func = uint32_t{};
        const auto result = findFunction( name, &func );
        if ( result != ResultCodesEnum::QCVM_OK ) {
            return result;
        }

        return setupFunction( &_functions[func] );
    }

    auto step() -> ResultCodesEnum {
        ++_currentStatementIndex;

        _currentStatement = &_statements[_currentStatementIndex];
        _eval[0] = reinterpret_cast<QCVMEval*>( &_globals[_currentStatement->_vars[0]] );
        _eval[1] = reinterpret_cast<QCVMEval*>( &_globals[_currentStatement->_vars[1]] );
        _eval[2] = reinterpret_cast<QCVMEval*>( &_globals[_currentStatement->_vars[2]] );

        ++_xstack._function->_profile;
        _xstack._statement = _currentStatementIndex;

        const auto opcode = static_cast<OpcodeEnum>( _currentStatement->_opcode );
        switch ( opcode ) {
            case OpcodeEnum::OPCODE_CALL0:
            case OpcodeEnum::OPCODE_CALL1:
            case OpcodeEnum::OPCODE_CALL2:
            case OpcodeEnum::OPCODE_CALL3:
            case OpcodeEnum::OPCODE_CALL4:
            case OpcodeEnum::OPCODE_CALL5:
            case OpcodeEnum::OPCODE_CALL6:
            case OpcodeEnum::OPCODE_CALL7:
            case OpcodeEnum::OPCODE_CALL8: {
                if ( _eval[0]->_func < 1 ) {
                    return ResultCodesEnum::QCVM_INVALID_FUNCTION;
                }

                _currentArgc = static_cast<int32_t>( opcode ) - static_cast<int32_t>( OpcodeEnum::OPCODE_CALL0 );

                _nextFunction = &_functions[_eval[0]->_func];

                if ( _nextFunction->_firstStatement < 1 ) {
                    return ResultCodesEnum::QCVM_BUILTIN_CALL;
                }

                const auto result = static_cast<ResultCodesEnum>(
                    static_cast<int32_t>( setupFunction( _nextFunction ) != ResultCodesEnum::QCVM_OK ) );
                if ( result != ResultCodesEnum::QCVM_OK ) {
                    return result;
                }

                return ResultCodesEnum::QCVM_OK;
            }

            case OpcodeEnum::OPCODE_RETURN:
            case OpcodeEnum::OPCODE_DONE: {
                _globals[d_ofsReturn] = _globals[_currentStatement->_vars[0]];
                _globals[d_ofsReturn + 1] = _globals[_currentStatement->_vars[0] + 1];
                _globals[d_ofsReturn + 2] = _globals[_currentStatement->_vars[0] + 2];

                const auto result = closeFunction();
                if ( result != ResultCodesEnum::QCVM_OK ) {
                    return result;
                }

                if ( _stackDepth == _exitDepth ) {
                    return ResultCodesEnum::QCVM_EXECUTION_FINISHED;
                }

                return ResultCodesEnum::QCVM_OK;
            }

            case OpcodeEnum::OPCODE_MUL_F: {
                _eval[2]->_f = _eval[0]->_f * _eval[1]->_f;
                break;
            }

            case OpcodeEnum::OPCODE_MUL_V: {
                _eval[2]->_f = _eval[0]->_v[0] * _eval[1]->_v[0] + _eval[0]->_v[1] * _eval[1]->_v[1] +
                               _eval[0]->_v[2] * _eval[1]->_v[2];
                break;
            }

            case OpcodeEnum::OPCODE_MUL_FV: {
                _eval[2]->_v[0] = _eval[0]->_f * _eval[1]->_v[0];
                _eval[2]->_v[1] = _eval[0]->_f * _eval[1]->_v[1];
                _eval[2]->_v[2] = _eval[0]->_f * _eval[1]->_v[2];
                break;
            }

            case OpcodeEnum::OPCODE_MUL_VF: {
                _eval[2]->_v[0] = _eval[1]->_f * _eval[0]->_v[0];
                _eval[2]->_v[1] = _eval[1]->_f * _eval[0]->_v[1];
                _eval[2]->_v[2] = _eval[1]->_f * _eval[0]->_v[2];
                break;
            }

            case OpcodeEnum::OPCODE_DIV_F: {
                _eval[2]->_f = _eval[0]->_f / _eval[1]->_f;
                break;
            }

            case OpcodeEnum::OPCODE_ADD_F: {
                _eval[2]->_f = _eval[0]->_f + _eval[1]->_f;
                break;
            }

            case OpcodeEnum::OPCODE_ADD_V: {
                _eval[2]->_v[0] = _eval[0]->_v[0] + _eval[1]->_v[0];
                _eval[2]->_v[1] = _eval[0]->_v[1] + _eval[1]->_v[1];
                _eval[2]->_v[2] = _eval[0]->_v[2] + _eval[1]->_v[2];
                break;
            }

            case OpcodeEnum::OPCODE_SUB_F: {
                _eval[2]->_f = _eval[0]->_f - _eval[1]->_f;
                break;
            }

            case OpcodeEnum::OPCODE_SUB_V: {
                _eval[2]->_v[0] = _eval[0]->_v[0] - _eval[1]->_v[0];
                _eval[2]->_v[1] = _eval[0]->_v[1] - _eval[1]->_v[1];
                _eval[2]->_v[2] = _eval[0]->_v[2] - _eval[1]->_v[2];
                break;
            }

            case OpcodeEnum::OPCODE_EQ_F: {
                _eval[2]->_f = _eval[0]->_f == _eval[1]->_f;
                break;
            }

            case OpcodeEnum::OPCODE_EQ_V: {
                _eval[2]->_f = ( _eval[0]->_v[0] == _eval[1]->_v[0] ) && ( _eval[0]->_v[1] == _eval[1]->_v[1] ) &&
                               ( _eval[0]->_v[2] == _eval[1]->_v[2] );
                break;
            }

            case OpcodeEnum::OPCODE_EQ_S: {
                _eval[2]->_f = !std::strcmp( stringFromOffset( _eval[0]->_s ), stringFromOffset( _eval[1]->_s ) );
                break;
            }

            case OpcodeEnum::OPCODE_EQ_E: {
                _eval[2]->_f = _eval[0]->_i == _eval[1]->_i;
                break;
            }

            case OpcodeEnum::OPCODE_EQ_FNC: {
                _eval[2]->_f = _eval[0]->_func == _eval[1]->_func;
                break;
            }

            case OpcodeEnum::OPCODE_NE_F: {
                _eval[2]->_f = _eval[0]->_f != _eval[1]->_f;
                break;
            }

            case OpcodeEnum::OPCODE_NE_V: {
                _eval[2]->_f = ( _eval[0]->_v[0] != _eval[1]->_v[0] ) || ( _eval[0]->_v[1] != _eval[1]->_v[1] ) ||
                               ( _eval[0]->_v[2] != _eval[1]->_v[2] );
                break;
            }

            case OpcodeEnum::OPCODE_NE_S: {
                _eval[2]->_f = static_cast<float>(
                    std::strcmp( stringFromOffset( _eval[0]->_s ), stringFromOffset( _eval[1]->_s ) ) );
                break;
            }

            case OpcodeEnum::OPCODE_NE_E: {
                _eval[2]->_f = _eval[0]->_i != _eval[1]->_i;
                break;
            }

            case OpcodeEnum::OPCODE_NE_FNC: {
                _eval[2]->_f = _eval[0]->_func != _eval[1]->_func;
                break;
            }

            case OpcodeEnum::OPCODE_LE: {
                _eval[2]->_f = _eval[0]->_f <= _eval[1]->_f;
                break;
            }

            case OpcodeEnum::OPCODE_GE: {
                _eval[2]->_f = _eval[0]->_f >= _eval[1]->_f;
                break;
            }

            case OpcodeEnum::OPCODE_LT: {
                _eval[2]->_f = _eval[0]->_f < _eval[1]->_f;
                break;
            }

            case OpcodeEnum::OPCODE_GT: {
                _eval[2]->_f = _eval[0]->_f > _eval[1]->_f;
                break;
            }

            case OpcodeEnum::OPCODE_LOAD_F:
            case OpcodeEnum::OPCODE_LOAD_S:
            case OpcodeEnum::OPCODE_LOAD_ENT:
            case OpcodeEnum::OPCODE_LOAD_FLD:
            case OpcodeEnum::OPCODE_LOAD_FNC: {
                _eval[0] = reinterpret_cast<QCVMEval*>( fieldPointer( _eval[0]->_e, _eval[1]->_i ) );
                _eval[2]->_i = _eval[0]->_i;
                break;
            }

            case OpcodeEnum::OPCODE_LOAD_V: {
                _eval[0] = reinterpret_cast<QCVMEval*>( fieldPointer( _eval[0]->_e, _eval[1]->_i ) );
                _eval[2]->_v[0] = _eval[0]->_v[0];
                _eval[2]->_v[1] = _eval[0]->_v[1];
                _eval[2]->_v[2] = _eval[0]->_v[2];
                break;
            }

            case OpcodeEnum::OPCODE_ADDRESS: {
                auto* fieldPtr = fieldPointer( _eval[0]->_e, _eval[1]->_i );
                _eval[2]->_i = static_cast<int32_t>( reinterpret_cast<uint8_t*>( fieldPtr ) -
                                                     reinterpret_cast<uint8_t*>( _entities ) );
                break;
            }

            case OpcodeEnum::OPCODE_STORE_F:
            case OpcodeEnum::OPCODE_STORE_S:
            case OpcodeEnum::OPCODE_STORE_ENT:
            case OpcodeEnum::OPCODE_STORE_FLD:
            case OpcodeEnum::OPCODE_STORE_FNC: {
                _eval[1]->_i = _eval[0]->_i;
                break;
            }

            case OpcodeEnum::OPCODE_STORE_V: {
                _eval[1]->_v[0] = _eval[0]->_v[0];
                _eval[1]->_v[1] = _eval[0]->_v[1];
                _eval[1]->_v[2] = _eval[0]->_v[2];
                break;
            }

            case OpcodeEnum::OPCODE_STOREP_F:
            case OpcodeEnum::OPCODE_STOREP_S:
            case OpcodeEnum::OPCODE_STOREP_ENT:
            case OpcodeEnum::OPCODE_STOREP_FLD:
            case OpcodeEnum::OPCODE_STOREP_FNC: {
                auto* temp = reinterpret_cast<QCVMEval*>( reinterpret_cast<uint8_t*>( _entities ) + _eval[1]->_i );
                temp->_i = _eval[0]->_i;
                break;
            }

            case OpcodeEnum::OPCODE_STOREP_V: {
                auto* temp = reinterpret_cast<QCVMEval*>( reinterpret_cast<uint8_t*>( _entities ) + _eval[1]->_i );
                temp->_v[0] = _eval[0]->_v[0];
                temp->_v[1] = _eval[0]->_v[1];
                temp->_v[2] = _eval[0]->_v[2];
                break;
            }

            case OpcodeEnum::OPCODE_NOT_F: {
                _eval[2]->_f = !_eval[0]->_f;
                break;
            }

            case OpcodeEnum::OPCODE_NOT_V: {
                _eval[2]->_f = !_eval[0]->_v[0] && !_eval[0]->_v[1] && !_eval[0]->_v[2];
                break;
            }

            case OpcodeEnum::OPCODE_NOT_S: {
                _eval[2]->_f = !_eval[0]->_s || !_strings[_eval[0]->_s];
                break;
            }

            case OpcodeEnum::OPCODE_NOT_ENT: {
                _eval[2]->_f = !_eval[0]->_e;
                break;
            }

            case OpcodeEnum::OPCODE_NOT_FNC: {
                _eval[2]->_f = !_eval[0]->_func;
                break;
            }

            case OpcodeEnum::OPCODE_IF: {
                if ( _eval[0]->_i ) {
                    _currentStatementIndex += _currentStatement->_vars[1] - 1;
                }
                break;
            }

            case OpcodeEnum::OPCODE_IFNOT: {
                if ( !_eval[0]->_i ) {
                    _currentStatementIndex += _currentStatement->_vars[1] - 1;
                }
                break;
            }

            case OpcodeEnum::OPCODE_STATE: {
                return ResultCodesEnum::QCVM_STATE_CALL;
            }

            case OpcodeEnum::OPCODE_GOTO: {
                _currentStatementIndex += _currentStatement->_vars[0] - 1;
                break;
            }

            case OpcodeEnum::OPCODE_AND_F: {
                _eval[2]->_f = _eval[0]->_f && _eval[1]->_f;
                break;
            }

            case OpcodeEnum::OPCODE_OR_F: {
                _eval[2]->_f = _eval[0]->_f || _eval[1]->_f;
                break;
            }

            case OpcodeEnum::OPCODE_BITAND_F: {
                _eval[2]->_f =
                    static_cast<float>( static_cast<int32_t>( _eval[0]->_f ) & static_cast<int32_t>( _eval[1]->_f ) );
                break;
            }

            case OpcodeEnum::OPCODE_BITOR_F: {
                _eval[2]->_f =
                    static_cast<float>( static_cast<int32_t>( _eval[0]->_f ) | static_cast<int32_t>( _eval[1]->_f ) );
                break;
            }

            default: {
                return ResultCodesEnum::QCVM_INVALID_OPCODE;
            }
        }

        return ResultCodesEnum::QCVM_OK;
    }

    auto run( const char* name ) -> ResultCodesEnum {
        if ( !name ) {
            return ResultCodesEnum::QCVM_NULL_POINTER;
        }

        _exitDepth = _stackDepth;

        auto result = load( name );
        if ( result != ResultCodesEnum::QCVM_OK ) {
            return result;
        }

        result = ResultCodesEnum::QCVM_OK;
        auto running = true;
        while ( running ) {
            result = step();

            switch ( result ) {
                case ResultCodesEnum::QCVM_OK: {
                    break;
                }

                case ResultCodesEnum::QCVM_BUILTIN_CALL: {
                    if ( _nextFunction->_firstStatement == 0 ) {
                        const char* builtinName = stringFromOffset( _nextFunction->_ofsName );

                        for ( size_t i{}; i < _numBuiltins; ++i ) {
                            if ( std::strcmp( builtinName, _builtins[i]._name ) == 0 ) {
                                _builtins[i]._func( this, _builtins[i]._user );
                                _nextFunction->_firstStatement = -1 * static_cast<int32_t>( i + 1 );
                                result = ResultCodesEnum::QCVM_OK;
                                break;
                            }
                        }
                    } else if ( _nextFunction->_firstStatement < 0 ) {
                        const auto builtin = ( -1 * _nextFunction->_firstStatement ) - 1;

                        if ( builtin < 0 || builtin >= static_cast<int32_t>( _numBuiltins ) ) {
                            result = ResultCodesEnum::QCVM_BUILTIN_NOT_FOUND;
                        } else {
                            _builtins[builtin]._func( this, _builtins[builtin]._user );
                            result = ResultCodesEnum::QCVM_OK;
                        }
                    }

                    if ( result != ResultCodesEnum::QCVM_OK ) {
                        return result;
                    } else {
                        break;
                    }
                }

                case ResultCodesEnum::QCVM_STATE_CALL: {
                    if ( _stateCallback ) {
                        result = _stateCallback( this, _eval[0]->_f, _eval[1]->_func, _stateCallbackUser );
                        if ( result != ResultCodesEnum::QCVM_OK ) {
                            return result;
                        }
                    }
                    break;
                }

                case ResultCodesEnum::QCVM_EXECUTION_FINISHED: {
                    return ResultCodesEnum::QCVM_OK;
                }

                default: {
                    return result;
                }
            }
        }

        return result;
    }

    auto returnString( const char* s ) -> ResultCodesEnum {
        if ( !_tempstrings || !_tempstringsPtr || _lenTempstrings <= 1 ) {
            return ResultCodesEnum::QCVM_NO_TEMPSTRINGS;
        }

        auto* tempstringsEnd = _tempstrings + _lenTempstrings;
        const auto len = std::strlen( s );

        if ( _tempstringsPtr + len >= tempstringsEnd ) {
            _tempstringsPtr = _tempstrings + 1;
        }

        _globals[d_ofsReturn]._i = -1 * static_cast<int32_t>( _tempstringsPtr - _tempstrings );
        _globals[d_ofsReturn + 1]._i = 0;
        _globals[d_ofsReturn + 2]._i = 0;

        while ( *s != '\0' && _tempstringsPtr < tempstringsEnd ) {
            *_tempstringsPtr++ = *s++;
        }

        *_tempstringsPtr = '\0';

        return ResultCodesEnum::QCVM_OK;
    }

    auto returnFloat( float f ) -> ResultCodesEnum {
        _globals[d_ofsReturn]._f = f;
        _globals[d_ofsReturn + 1]._f = 0;
        _globals[d_ofsReturn + 2]._f = 0;

        return ResultCodesEnum::QCVM_OK;
    }

    auto returnVector( float x, float y, float z ) -> ResultCodesEnum {
        _globals[d_ofsReturn]._f = x;
        _globals[d_ofsReturn + 1]._f = y;
        _globals[d_ofsReturn + 2]._f = z;

        return ResultCodesEnum::QCVM_OK;
    }

    auto returnEntity( uint32_t e ) -> ResultCodesEnum {
        _globals[d_ofsReturn]._ui = e;
        _globals[d_ofsReturn + 1]._ui = 0;
        _globals[d_ofsReturn + 2]._ui = 0;

        return ResultCodesEnum::QCVM_OK;
    }

    auto queryArgumentCount( int32_t* argc ) -> ResultCodesEnum {
        if ( argc ) {
            *argc = _currentArgc;
        }

        return ResultCodesEnum::QCVM_OK;
    }

    auto getReturnFloat( float* f ) -> ResultCodesEnum {
        if ( f ) {
            *f = _globals[d_ofsReturn]._f;
        }

        return ResultCodesEnum::QCVM_OK;
    }

    auto getReturnVector( float* x, float* y, float* z ) -> ResultCodesEnum {
        if ( x ) {
            *x = _globals[d_ofsReturn]._f;
        }

        if ( y ) {
            *y = _globals[d_ofsReturn + 1]._f;
        }

        if ( z ) {
            *z = _globals[d_ofsReturn + 2]._f;
        }

        return ResultCodesEnum::QCVM_OK;
    }

    auto getReturnInt( int32_t* i ) -> ResultCodesEnum {
        if ( i ) {
            *i = _globals[d_ofsReturn]._i;
        }

        return ResultCodesEnum::QCVM_OK;
    }

    auto getReturnEntity( uint32_t* e ) -> ResultCodesEnum {
        if ( e ) {
            *e = _globals[d_ofsReturn]._ui;
        }

        return ResultCodesEnum::QCVM_OK;
    }

    auto getArgumentString( int32_t i, const char** s ) -> ResultCodesEnum {
        if ( i < 0 || i >= 8 ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        if ( s ) {
            *s = stringFromOffset( _globals[d_ofsParm0 + ( i * 3 )]._i );
        }

        return ResultCodesEnum::QCVM_OK;
    }

    auto getArgumentFloat( int32_t i, float* f ) -> ResultCodesEnum {
        if ( i < 0 || i >= 8 ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        if ( f ) {
            *f = _globals[d_ofsParm0 + ( i * 3 )]._f;
        }

        return ResultCodesEnum::QCVM_OK;
    }

    auto getArgumentInt( int32_t i, int32_t* n ) -> ResultCodesEnum {
        if ( i < 0 || i >= 8 ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        if ( n ) {
            *n = _globals[d_ofsParm0 + ( i * 3 )]._i;
        }

        return ResultCodesEnum::QCVM_OK;
    }

    auto getArgumentVector( int32_t i, float* x, float* y, float* z ) -> ResultCodesEnum {
        if ( i < 0 || i >= 8 ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        if ( x ) {
            *x = _globals[d_ofsParm0 + ( i * 3 )]._f;
        }

        if ( y ) {
            *y = _globals[d_ofsParm0 + ( i * 3 ) + 1]._f;
        }

        if ( z ) {
            *z = _globals[d_ofsParm0 + ( i * 3 ) + 2]._f;
        }

        return ResultCodesEnum::QCVM_OK;
    }

    auto getArgumentEntity( int32_t i, uint32_t* e ) -> ResultCodesEnum {
        if ( i < 0 || i >= 8 ) {
            return ResultCodesEnum::QCVM_ARGUMENT_OUT_OF_RANGE;
        }

        if ( e ) {
            *e = _globals[d_ofsParm0 + ( i * 3 )]._ui;
        }

        return ResultCodesEnum::QCVM_OK;
    }

private:
    static auto little16( uint16_t n ) -> uint16_t {
        if constexpr ( std::endian::native == std::endian::big ) {
            return std::byteswap( n );
        } else {
            return n;
        }
    }

    static auto little32( uint32_t n ) -> uint32_t {
        if constexpr ( std::endian::native == std::endian::big ) {
            return std::byteswap( n );
        } else {
            return n;
        }
    }

    static auto littleFloat( float f ) -> float {
        if constexpr ( std::endian::native == std::endian::big ) {
            const auto n = little32( std::bit_cast<uint32_t>( f ) );
            return std::bit_cast<float>( n );
        } else {
            return f;
        }
    }

    auto stringFromOffset( int32_t s ) -> const char* {
        if ( s < 0 ) {
            s = s * -1;

            if ( s >= static_cast<int32_t>( _lenTempstrings ) ) {
                return &_tempstrings[0];
            }

            return &_tempstrings[s];
        } else {
            if ( s >= static_cast<int32_t>( _lenStrings ) ) {
                return &_strings[0];
            }

            return &_strings[s];
        }
    }

    auto findFunction( const char* name, uint32_t* out ) -> ResultCodesEnum {
        if ( !name ) {
            return ResultCodesEnum::QCVM_NULL_POINTER;
        }

        for ( size_t i{}; i < _numFunctions; ++i ) {
            if ( std::strcmp( name, stringFromOffset( _functions[i]._ofsName ) ) == 0 ) {
                if ( out ) {
                    *out = static_cast<uint32_t>( i );
                }
                return ResultCodesEnum::QCVM_OK;
            }
        }

        return ResultCodesEnum::QCVM_FUNCTION_NOT_FOUND;
    }

    auto setupFunction( QCVMFunctionSct* func ) -> ResultCodesEnum {
        if ( !func ) {
            return ResultCodesEnum::QCVM_NULL_POINTER;
        }

        _stack[_stackDepth] = _xstack;
        ++_stackDepth;
        if ( _stackDepth >= d_qcvmStackDepth ) {
            return ResultCodesEnum::QCVM_STACK_OVERFLOW;
        }

        for ( int32_t i{}; i < func->_numLocals; ++i ) {
            _localStack[_localStackUsed + i] = _globals[func->_firstParm + i]._i;
        }
        _localStackUsed += func->_numLocals;

        auto p = func->_firstParm;
        for ( int32_t i{}; i < func->_numParms; ++i ) {
            for ( int32_t x{}; x < func->_parmSizes[i]; ++x ) {
                _globals[p]._i = _globals[d_ofsParm0 + i * 3 + x]._i;
                ++p;
            }
        }

        _currentFunction = func;
        _xstack._function = func;
        _currentStatementIndex = func->_firstStatement - 1;

        return ResultCodesEnum::QCVM_OK;
    }

    auto closeFunction() -> ResultCodesEnum {
        if ( _stackDepth <= 0 ) {
            return ResultCodesEnum::QCVM_STACK_UNDERFLOW;
        }

        const auto numLocals = _xstack._function->_numLocals;
        _localStackUsed -= numLocals;

        if ( _localStackUsed < 0 ) {
            return ResultCodesEnum::QCVM_STACK_UNDERFLOW;
        }

        for ( int32_t i{}; i < numLocals; ++i ) {
            _globals[_xstack._function->_firstParm + i]._i = _localStack[_localStackUsed + i];
        }

        --_stackDepth;
        _xstack._function = _stack[_stackDepth]._function;
        _currentStatementIndex = _stack[_stackDepth]._statement;

        return ResultCodesEnum::QCVM_OK;
    }

    auto fieldPointer( uint32_t e, int32_t o ) -> uint32_t* {
        return &( reinterpret_cast<uint32_t*>( _entities ) + ( e * _header._numEntityFields ) )[o];
    }

public:
    size_t _lenProgs{};
    void* _progs{};

    size_t _lenEntities{};
    void* _entities{};

    QCVMStateCallbackType _stateCallback{};

    void* _stateCallbackUser{};

    size_t _numBuiltins{};
    QCVMBuiltinSct* _builtins{};

    size_t _lenTempstrings{};
    char* _tempstrings{};

    QCVMHeaderSct _header{};

    size_t _numStatements{};
    QCVMStatementSct* _statements{};

    size_t _numFunctions{};
    QCVMFunctionSct* _functions{};

    size_t _lenStrings{};
    char* _strings{};

    size_t _numFieldVars{};
    QCVMVarSct* _fieldVars{};

    size_t _numGlobalVars{};
    QCVMVarSct* _globalVars{};

    size_t _numGlobals{};
    QCVMGlobal* _globals{};

    std::array<QCVMStackSct, d_qcvmStackDepth> _stack{};
    int32_t _stackDepth{};
    std::array<int32_t, d_qcvmLocalStackDepth> _localStack{};
    int32_t _localStackUsed{};
    QCVMStackSct _xstack{};

    QCVMFunctionSct* _currentFunction{};
    QCVMFunctionSct* _nextFunction{};
    QCVMStatementSct* _currentStatement{};

    int32_t _currentStatementIndex{};
    int32_t _currentBuiltin{};
    int32_t _exitDepth{};
    int32_t _currentArgc{};

    char* _tempstringsPtr{};

    std::array<QCVMEval*, 3> _eval{};
};

}  // namespace tire
