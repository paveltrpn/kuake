// Portions of this code is belongs to erysdren QCVM library (https://github.com/erysdren/QCVM).
// Distributed under MIT license.

// NOLINTBEGIN(cppcoreguidelines-pro-type-union-access)
module;

#include <array>
#include <vector>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <stack>
#include <string_view>

export module gamelib : qcvm;

import progdat;

import : edictsvector;
import : qcvmdef;
import : tempstrings;

namespace tire {

constexpr auto d_emptyTempstring = std::array{ '\0' };
constexpr auto d_tempStringSize = size_t{ 16384 };

export auto resultString( int32_t r ) -> const char* {
    if ( r < 0 || r >= static_cast<int32_t>( ResultCodesEnum::QCVM_NUM_RESULT_CODES ) ) {
        return d_resultStrings[static_cast<size_t>( ResultCodesEnum::QCVM_INVALID_RESULT_CODE )];
    }

    return d_resultStrings[static_cast<size_t>( r )];
}

export auto resultString( ResultCodesEnum r ) -> const char* {
    return resultString( static_cast<int32_t>( r ) );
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

    auto initialize() -> ResultCodesEnum {
        if ( !_progData ) {
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        if ( !_entitiesData ) {
            return ResultCodesEnum::QCVM_NO_ENTITIES;
        }

        const auto requiredSize =
            _entitiesData->entityFieldOffset() + _progData->numEntityFields() * sizeof( uint32_t );
        if ( _entitiesData->edictSize() < requiredSize ) {
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        if ( _entitiesData->storageSize() < _entitiesData->edictSize() ) {
            return ResultCodesEnum::QCVM_NO_ENTITIES;
        }

        _tempStringsData = std::make_shared<TempStrings>( d_tempStringSize );

        _stack = std::stack<QCVMStackSct>{};
        _localStack = std::stack<int32_t>{};

        // Register QuakeC builtins.
        _numBuiltins = registerBuiltins();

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

        return setupFunction( &_progData->functions()[func] );
    }

    auto load( uint32_t functionIndex ) -> ResultCodesEnum {
        if ( functionIndex == 0 || functionIndex >= _progData->functions().size() ) {
            return ResultCodesEnum::QCVM_INVALID_FUNCTION;
        }

        const auto* function = &_progData->functions()[functionIndex];
        if ( function->_firstStatement < 1 ) {
            return ResultCodesEnum::QCVM_INVALID_FUNCTION;
        }

        return setupFunction( &_progData->functions()[functionIndex] );
    }

    auto step() -> ResultCodesEnum {
        ++_currentStatementIndex;

        auto globals = _progData->globals();

        _currentStatement = nullptr;
        _eval = {};

        if ( _currentStatementIndex < 0 ||
             static_cast<size_t>( _currentStatementIndex ) >= _progData->statements().size() ) {
            return ResultCodesEnum::QCVM_INVALID_PROGS;
        }

        _currentStatement = &_progData->statements()[_currentStatementIndex];

        const auto opcode = static_cast<OpcodeEnum>( _currentStatement->_opcode );
        if ( opcode >= OpcodeEnum::NUM_OPCODES ) {
            return ResultCodesEnum::QCVM_INVALID_OPCODE;
        }

        auto operandCount = _eval.size();
        if ( opcode == OpcodeEnum::OPCODE_GOTO ) {
            operandCount = 0;
        } else if ( opcode == OpcodeEnum::OPCODE_IF || opcode == OpcodeEnum::OPCODE_IFNOT ) {
            operandCount = 1;
        }

        for ( size_t i{}; i < operandCount; ++i ) {
            const auto operand = _currentStatement->_vars[i];
            if ( operand < 0 || static_cast<size_t>( operand ) >= globals.size() ) {
                return ResultCodesEnum::QCVM_INVALID_PROGS;
            }

            _eval[i] = reinterpret_cast<QCVMEval*>( &globals[static_cast<size_t>( operand )] );
        }

        ++_xstack._function->_profile;
        _xstack._statement = _currentStatementIndex;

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
                if ( _eval[0]->_func < 1 || static_cast<size_t>( _eval[0]->_func ) >= _progData->functions().size() ) {
                    return ResultCodesEnum::QCVM_INVALID_FUNCTION;
                }

                _currentArgc = static_cast<int32_t>( opcode ) - static_cast<int32_t>( OpcodeEnum::OPCODE_CALL0 );

                _nextFunction = &_progData->functions()[_eval[0]->_func];

                if ( _nextFunction->_firstStatement < 1 ) {
                    return ResultCodesEnum::QCVM_BUILTIN_CALL;
                }

                const auto result = setupFunction( _nextFunction );
                if ( result != ResultCodesEnum::QCVM_OK ) {
                    return result;
                }

                return ResultCodesEnum::QCVM_OK;
            }

            case OpcodeEnum::OPCODE_RETURN:
            case OpcodeEnum::OPCODE_DONE: {
                const auto source = _currentStatement->_vars[0];
                if ( source < 0 || static_cast<size_t>( source ) >= globals.size() ||
                     globals.size() - static_cast<size_t>( source ) < 3 ) {
                    return ResultCodesEnum::QCVM_INVALID_PROGS;
                }

                const auto sourceIndex = static_cast<size_t>( source );
                globals[d_ofsReturn] = globals[sourceIndex];
                globals[d_ofsReturn + 1] = globals[sourceIndex + 1];
                globals[d_ofsReturn + 2] = globals[sourceIndex + 2];

                const auto result = closeFunction();
                if ( result != ResultCodesEnum::QCVM_OK ) {
                    return result;
                }

                if ( _stack.size() == _exitDepth ) {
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
                _eval[2]->_f = std::strcmp( stringFromOffset( _eval[0]->_s ), stringFromOffset( _eval[1]->_s ) ) != 0;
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
                                                     reinterpret_cast<uint8_t*>( _entitiesData->entityStorage() ) );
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
                auto* temp = reinterpret_cast<QCVMEval*>( reinterpret_cast<uint8_t*>( _entitiesData->entityStorage() ) +
                                                          _eval[1]->_i );
                temp->_i = _eval[0]->_i;
                break;
            }

            case OpcodeEnum::OPCODE_STOREP_V: {
                auto* temp = reinterpret_cast<QCVMEval*>( reinterpret_cast<uint8_t*>( _entitiesData->entityStorage() ) +
                                                          _eval[1]->_i );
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
                _eval[2]->_f = !_eval[0]->_s || !_progData->strings()[_eval[0]->_s];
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

        _exitDepth = _stack.size();

        const auto result = load( name );
        if ( result != ResultCodesEnum::QCVM_OK ) {
            return result;
        }

        return executeProgram();
    }

    auto run( uint32_t functionIndex ) -> ResultCodesEnum {
        _exitDepth = _stack.size();

        const auto result = load( functionIndex );
        if ( result != ResultCodesEnum::QCVM_OK ) {
            return result;
        }

        return executeProgram();
    }

    auto returnString( const char* s ) -> ResultCodesEnum {
        if ( !_tempStringsData ) {
            return ResultCodesEnum::QCVM_NO_TEMPSTRINGS;
        }

        const auto offset = _tempStringsData->store( std::string_view{ s } );
        if ( !offset.has_value() ) {
            return ResultCodesEnum::QCVM_NO_TEMPSTRINGS;
        }

        auto globals = _progData->globals();
        globals[d_ofsReturn]._i = offset.value();
        globals[d_ofsReturn + 1]._i = 0;
        globals[d_ofsReturn + 2]._i = 0;

        return ResultCodesEnum::QCVM_OK;
    }

    auto returnFloat( float f ) -> ResultCodesEnum {
        auto globals = _progData->globals();
        globals[d_ofsReturn]._f = f;
        globals[d_ofsReturn + 1]._f = 0;
        globals[d_ofsReturn + 2]._f = 0;

        return ResultCodesEnum::QCVM_OK;
    }

    auto returnVector( float x, float y, float z ) -> ResultCodesEnum {
        auto globals = _progData->globals();
        globals[d_ofsReturn]._f = x;
        globals[d_ofsReturn + 1]._f = y;
        globals[d_ofsReturn + 2]._f = z;

        return ResultCodesEnum::QCVM_OK;
    }

    auto returnEntity( uint32_t e ) -> ResultCodesEnum {
        auto globals = _progData->globals();
        globals[d_ofsReturn]._ui = e;
        globals[d_ofsReturn + 1]._ui = 0;
        globals[d_ofsReturn + 2]._ui = 0;

        return ResultCodesEnum::QCVM_OK;
    }

    auto queryArgumentCount( int32_t* argc ) -> ResultCodesEnum {
        if ( argc ) {
            *argc = _currentArgc;
        }

        return ResultCodesEnum::QCVM_OK;
    }

    auto stringFromOffset( int32_t s ) -> const char* {
        if ( s < 0 ) {
            if ( !_tempStringsData ) {
                return d_emptyTempstring.data();
            }

            return _tempStringsData->string( s );
        }

        const auto string = _progData->string( s );
        if ( !string.has_value() ) {
            return _progData->strings().data();
        }

        return string.value().data();
    }

private:
    // Цикл выполнения (PR_ExecuteProgram).
    //
    // Виртуальная машина работает как регистровая/адресная машина
    // над плоским массивом pr_globals. Инструкции читают и
    // пишут значения по индексам `a`, `b`, `c`. А `c` часто
    // служит адресом результата.
    auto executeProgram() -> ResultCodesEnum {
        while ( true ) {
            auto result = step();

            switch ( result ) {
                case ResultCodesEnum::QCVM_OK: {
                    break;
                }

                case ResultCodesEnum::QCVM_BUILTIN_CALL: {
                    if ( _nextFunction->_firstStatement == 0 ) {
                        const char* builtinName = stringFromOffset( _nextFunction->_ofsName );
                        result = ResultCodesEnum::QCVM_BUILTIN_NOT_FOUND;

                        for ( size_t i{}; i < _numBuiltins; ++i ) {
                            if ( std::strcmp( builtinName, _builtins[i]._name ) == 0 ) {
                                result = _builtins[i]._func( this, _builtins[i]._user );
                                if ( result == ResultCodesEnum::QCVM_OK ) {
                                    _nextFunction->_firstStatement = -1 * static_cast<int32_t>( i + 1 );
                                }
                                break;
                            }
                        }
                    } else if ( _nextFunction->_firstStatement < 0 ) {
                        const auto builtin = ( -1 * _nextFunction->_firstStatement ) - 1;

                        if ( builtin < 0 || builtin >= static_cast<int32_t>( _numBuiltins ) ) {
                            result = ResultCodesEnum::QCVM_BUILTIN_NOT_FOUND;
                        } else {
                            result = _builtins[builtin]._func( this, _builtins[builtin]._user );
                        }
                    }

                    if ( result != ResultCodesEnum::QCVM_OK ) {
                        return result;
                    }
                    break;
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
    }

    auto findFunction( const char* name, uint32_t* out ) -> ResultCodesEnum {
        if ( !name ) {
            return ResultCodesEnum::QCVM_NULL_POINTER;
        }

        for ( size_t i{}; i < _progData->functions().size(); ++i ) {
            if ( std::strcmp( name, stringFromOffset( _progData->functions()[i]._ofsName ) ) == 0 ) {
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

        if ( _stack.size() >= static_cast<size_t>( d_qcvmStackDepth ) ) {
            return ResultCodesEnum::QCVM_STACK_OVERFLOW;
        }

        _stack.push( _xstack );

        const auto localsCapacity = static_cast<size_t>( d_qcvmLocalStackDepth ) - _localStack.size();
        if ( func->_numLocals < 0 || static_cast<size_t>( func->_numLocals ) > localsCapacity ) {
            return ResultCodesEnum::QCVM_STACK_OVERFLOW;
        }

        auto globals = _progData->globals();

        for ( int32_t i{}; i < func->_numLocals; ++i ) {
            _localStack.push( globals[func->_firstParm + i]._i );
        }

        auto p = func->_firstParm;
        for ( int32_t i{}; i < func->_numParms; ++i ) {
            for ( int32_t x{}; x < func->_parmSizes[i]; ++x ) {
                globals[p]._i = globals[d_ofsParm0 + i * 3 + x]._i;
                ++p;
            }
        }

        _currentFunction = func;
        _xstack._function = func;
        _currentStatementIndex = func->_firstStatement - 1;

        return ResultCodesEnum::QCVM_OK;
    }

    auto closeFunction() -> ResultCodesEnum {
        if ( _stack.empty() ) {
            return ResultCodesEnum::QCVM_STACK_UNDERFLOW;
        }

        const auto numLocals = _xstack._function->_numLocals;

        if ( numLocals < 0 || static_cast<size_t>( numLocals ) > _localStack.size() ) {
            return ResultCodesEnum::QCVM_STACK_UNDERFLOW;
        }

        auto globals = _progData->globals();

        for ( int32_t i = numLocals; i > 0; --i ) {
            globals[_xstack._function->_firstParm + ( i - 1 )]._i = _localStack.top();
            _localStack.pop();
        }

        _xstack._function = _stack.top()._function;
        _currentStatementIndex = _stack.top()._statement;
        _stack.pop();

        return ResultCodesEnum::QCVM_OK;
    }

    auto fieldPointer( uint32_t e, int32_t o ) -> uint32_t* {
        auto* entity = _entitiesData->bytesAt( e );
        return reinterpret_cast<uint32_t*>( entity + _entitiesData->entityFieldOffset() ) + o;
    }

    // Отрицательные номера функций в таблице функций (first_statement < 0) обозначают
    // нативные C-функции движка (например, спавн сущностей, трассировку лучей,
    // звук, работу со строками и математику). При вызове такого builtin VM
    // передаёт управление соответствующему C-обработчику по индексу в массиве pr_builtins.
    //
    // Return registered builins count.
    [[maybe_unused]]
    auto registerBuiltins() -> size_t;

public:
    // Progs data blob shared with the game.
    std::shared_ptr<ProgData> _progData{};

    // Edicts vector shared with the game.
    //
    // +-- edict 0 ------------------------------------------------+
    // |   служебные поля | entvars_t v | дополнительные QC-поля  |
    // +-----------------------------------------------------------+
    // +-- edict 1 ------------------------------------------------+
    // |   служебные поля | entvars_t v | дополнительные QC-поля  |
    // +-----------------------------------------------------------+
    //                               ...
    //                      шаг = edictSize()
    std::shared_ptr<EdictsVector<edict_t, d_maxEdicts>> _entitiesData{};

    // Tempstrings data blob.
    std::shared_ptr<TempStrings> _tempStringsData{};

    // NOTE: What the fuck is stata callback?
    QCVMStateCallbackType _stateCallback{};
    void* _stateCallbackUser{};

    // Builtin functions storage.
    std::vector<QCVMBuiltinSct> _builtins{};
    size_t _numBuiltins{};

    std::stack<QCVMStackSct> _stack{};
    std::stack<int32_t> _localStack{};
    QCVMStackSct _xstack{};

    QCVMFunctionSct* _currentFunction{};
    QCVMFunctionSct* _nextFunction{};
    QCVMStatementSct* _currentStatement{};

    int32_t _currentStatementIndex{};
    int32_t _currentBuiltin{};
    size_t _exitDepth{};
    int32_t _currentArgc{};

    std::array<QCVMEval*, 3> _eval{};
};

}  // namespace tire
// NOLINTEND(cppcoreguidelines-pro-type-union-access)
