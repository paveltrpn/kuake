// Portions of this code is related to erysdren QCVM library (https://github.com/erysdren/QCVM).

module;

#include <array>
#include <cstdint>

export module qcvm : qcvmdef;

namespace tire {

export enum class ResultCodesEnum : int32_t {
    QCVM_OK,
    QCVM_UNKNOWN_ERROR,
    QCVM_NULL_POINTER,
    QCVM_FUNCTION_NOT_FOUND,
    QCVM_INVALID_OPCODE,
    QCVM_INVALID_FUNCTION,
    QCVM_INVALID_RESULT_CODE,
    QCVM_BUILTIN_CALL,
    QCVM_STATE_CALL,
    QCVM_BUILTIN_NOT_FOUND,
    QCVM_EXECUTION_FINISHED,
    QCVM_INVALID_PROGS,
    QCVM_UNSUPPORTED_VERSION,
    QCVM_UNSUPPORTED_OPCODE,
    QCVM_UNSUPPORTED_FUNCTION,
    QCVM_STACK_OVERFLOW,
    QCVM_STACK_UNDERFLOW,
    QCVM_ARGUMENT_OUT_OF_RANGE,
    QCVM_NO_TEMPSTRINGS,
    QCVM_NO_ENTITIES,
    QCVM_NUM_RESULT_CODES
};

export enum class VariableTypesEnum : int32_t {
    QCVM_TYPE_VOID,
    QCVM_TYPE_STRING,
    QCVM_TYPE_FLOAT,
    QCVM_TYPE_VECTOR,
    QCVM_TYPE_ENTITY,
    QCVM_TYPE_FIELD,
    QCVM_TYPE_FUNCTION,
    QCVM_TYPE_POINTER
};

enum class OpcodeEnum : uint16_t {
    OPCODE_DONE,
    OPCODE_MUL_F,
    OPCODE_MUL_V,
    OPCODE_MUL_FV,
    OPCODE_MUL_VF,
    OPCODE_DIV_F,
    OPCODE_ADD_F,
    OPCODE_ADD_V,
    OPCODE_SUB_F,
    OPCODE_SUB_V,
    OPCODE_EQ_F,
    OPCODE_EQ_V,
    OPCODE_EQ_S,
    OPCODE_EQ_E,
    OPCODE_EQ_FNC,
    OPCODE_NE_F,
    OPCODE_NE_V,
    OPCODE_NE_S,
    OPCODE_NE_E,
    OPCODE_NE_FNC,
    OPCODE_LE,
    OPCODE_GE,
    OPCODE_LT,
    OPCODE_GT,
    OPCODE_LOAD_F,
    OPCODE_LOAD_V,
    OPCODE_LOAD_S,
    OPCODE_LOAD_ENT,
    OPCODE_LOAD_FLD,
    OPCODE_LOAD_FNC,
    OPCODE_ADDRESS,
    OPCODE_STORE_F,
    OPCODE_STORE_V,
    OPCODE_STORE_S,
    OPCODE_STORE_ENT,
    OPCODE_STORE_FLD,
    OPCODE_STORE_FNC,
    OPCODE_STOREP_F,
    OPCODE_STOREP_V,
    OPCODE_STOREP_S,
    OPCODE_STOREP_ENT,
    OPCODE_STOREP_FLD,
    OPCODE_STOREP_FNC,
    OPCODE_RETURN,
    OPCODE_NOT_F,
    OPCODE_NOT_V,
    OPCODE_NOT_S,
    OPCODE_NOT_ENT,
    OPCODE_NOT_FNC,
    OPCODE_IF,
    OPCODE_IFNOT,
    OPCODE_CALL0,
    OPCODE_CALL1,
    OPCODE_CALL2,
    OPCODE_CALL3,
    OPCODE_CALL4,
    OPCODE_CALL5,
    OPCODE_CALL6,
    OPCODE_CALL7,
    OPCODE_CALL8,
    OPCODE_STATE,
    OPCODE_GOTO,
    OPCODE_AND_F,
    OPCODE_OR_F,
    OPCODE_BITAND_F,
    OPCODE_BITOR_F,
    NUM_OPCODES
};

export struct QCVM;

export using QCVMBuiltinCallbackType = ResultCodesEnum ( * )( QCVM*, void* );
export using QCVMStateCallbackType = ResultCodesEnum ( * )( QCVM*, float, int32_t, void* );

export struct QCVMBuiltinSct {
    const char* _name;
    QCVMBuiltinCallbackType _func;
    void* _user;
};

export struct QCVMHeaderSct {
    uint32_t _version;
    uint32_t _crc;
    uint32_t _ofsStatements;
    uint32_t _numStatements;
    uint32_t _ofsGlobalVars;
    uint32_t _numGlobalVars;
    uint32_t _ofsFieldVars;
    uint32_t _numFieldVars;
    uint32_t _ofsFunctions;
    uint32_t _numFunctions;
    uint32_t _ofsStrings;
    uint32_t _lenStrings;
    uint32_t _ofsGlobals;
    uint32_t _numGlobals;
    uint32_t _numEntityFields;
};

export struct QCVMStatementSct {
    uint16_t _opcode;
    std::array<int16_t, 3> _vars;
};

export struct QCVMFunctionSct {
    int32_t _firstStatement;
    int32_t _firstParm;
    int32_t _numLocals;
    int32_t _profile;
    int32_t _ofsName;
    int32_t _ofsFilename;
    int32_t _numParms;
    std::array<uint8_t, 8> _parmSizes;
};

export struct QCVMVarSct {
    uint16_t _type;
    uint16_t _ofs;
    int32_t _name;
};

export union QCVMGlobal {
    float _f;
    int32_t _i;
    uint32_t _ui;
};

export struct QCVMStackSct {
    int32_t _statement;
    QCVMFunctionSct* _function;
};

export union QCVMEval {
    int32_t _s;
    float _f;
    std::array<float, 3> _v;
    int32_t _func;
    int32_t _field;
    int32_t _i;
    uint32_t _e;
};

export constexpr auto d_qcvmStackDepth = int32_t{ 32 };
export constexpr auto d_qcvmLocalStackDepth = int32_t{ 2048 };

constexpr auto d_progsVersionOld = uint32_t{ 3 };
constexpr auto d_progsVersionStandard = uint32_t{ 6 };
constexpr auto d_progsVersionExtended = uint32_t{ 7 };

constexpr auto d_ofsNull = int32_t{ 0 };
constexpr auto d_ofsReturn = int32_t{ 1 };
constexpr auto d_ofsParm0 = int32_t{ 4 };
constexpr auto d_ofsParm1 = int32_t{ 7 };
constexpr auto d_ofsParm2 = int32_t{ 10 };
constexpr auto d_ofsParm3 = int32_t{ 13 };
constexpr auto d_ofsParm4 = int32_t{ 16 };
constexpr auto d_ofsParm5 = int32_t{ 19 };
constexpr auto d_ofsParm6 = int32_t{ 22 };
constexpr auto d_ofsParm7 = int32_t{ 25 };
constexpr auto d_ofsReserved = int32_t{ 28 };

constexpr auto d_resultStrings = std::array{ "Ok",
                                             "Unknown error",
                                             "Unexpected NULL pointer",
                                             "Function not found",
                                             "Invalid opcode",
                                             "Invalid function",
                                             "Invalid result code",
                                             "Builtin call",
                                             "State call",
                                             "Builtin not found",
                                             "Execution finished",
                                             "Invalid progs data",
                                             "Unsupported progs version",
                                             "Unsupported opcode",
                                             "Unsupported function",
                                             "Stack overflow",
                                             "Stack underflow",
                                             "Argument index is out of range",
                                             "No tempstrings buffer found",
                                             "No entities buffer found" };

}  // namespace tire
