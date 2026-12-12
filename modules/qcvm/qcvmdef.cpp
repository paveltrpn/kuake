module;

#include <cstdint>

export module qcvm : qcvmdef;

namespace tire {

/* result codes */
enum ResultCodesEnum {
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

/* qcvm variable types */
enum VariableTypesEnum {
    QCVM_TYPE_VOID,
    QCVM_TYPE_STRING,
    QCVM_TYPE_FLOAT,
    QCVM_TYPE_VECTOR,
    QCVM_TYPE_ENTITY,
    QCVM_TYPE_FIELD,
    QCVM_TYPE_FUNCTION,
    QCVM_TYPE_POINTER
};

/** native functions
	 *
	 * these functions are called from qc if the call opcode is <=0. first,
	 * qcvm will see if the opcode number (made positive) is a valid index into
	 * the array. if not, it will search the array for one with a name string
	 * matching the function called from qc. NOTE: QCVM will update the opcode
	 * in memory to point to the correct builtin array index. this will make
	 * for slightly faster execution in further steps.
	 */
struct qcvm_builtin {
    const char* name;
    int ( *func )( struct qcvm* qcvm, void* user );
    void* user;
};

/* file header */
struct qcvm_header {
    uint32_t version;
    uint32_t crc;
    uint32_t ofs_statements;
    uint32_t num_statements;
    uint32_t ofs_global_vars;
    uint32_t num_global_vars;
    uint32_t ofs_field_vars;
    uint32_t num_field_vars;
    uint32_t ofs_functions;
    uint32_t num_functions;
    uint32_t ofs_strings;
    uint32_t len_strings;
    uint32_t ofs_globals;
    uint32_t num_globals;
    uint32_t num_entity_fields;
};

/* statements */
struct qcvm_statement {
    uint16_t opcode;
    int16_t vars[3];
};

/* functions */
struct qcvm_function {
    int32_t first_statement;
    int32_t first_parm;
    int32_t num_locals;
    int32_t profile;
    int32_t ofs_name;
    int32_t ofs_filename;
    int32_t num_parms;
    uint8_t parm_sizes[8];
};

/* field vars */
struct qcvm_var {
    uint16_t type;
    uint16_t ofs;
    int32_t name;
};

/* globals */
union qcvm_global {
    float f;
    int32_t i;
    uint32_t ui;
};

/* stack */
struct qcvm_stack {
    int32_t statement;
    struct qcvm_function* function;
};

/* function evaluation */
union qcvm_eval {
    int32_t s;
    float f;
    float v[3];
    int32_t func;
    int32_t field;
    int32_t i;
    uint32_t e;
};

}  // namespace tire
