// SPDX-License-Identifier: CC0-1.0
// How to undo one stack frame at one address of its function: where the frame is, and where the
// registers it saved are. src/sdk/unwind.c reads it from the compiler's frame tables and
// src/sdk/throw.c walks the stack with it. C.
#ifndef UNWIND_STATE_H
#define UNWIND_STATE_H

#include "common.h"

// Where a register of the caller is.
enum UnwindSaveRule {
    UNWIND_UNCHANGED = 0,           // still in the register
    UNWIND_IN_FRAME = 1,            // in memory, at the frame's address plus its value
    UNWIND_IN_REGISTER = 2          // in the register its value names
};

typedef struct UnwindState {
    u8* cfa;                        // the frame's address: the stack pointer at the call
    void* handlerTable;             // the function's handlers, null for none
    s64 cfaOffset;                  // cfa is cfaRegister's value plus this
    s64 argsSize;                   // the arguments pushed and not yet popped
    s64 value[80];                  // each register's offset or register, by its UnwindSaveRule
    u16 cfaRegister;
    u16 returnRegister;             // the register that holds the return address
    s8 rule[80];                    // an UnwindSaveRule for each register
} UnwindState;

typedef char check_UnwindState[sizeof(UnwindState) == 0x2F0 ? 1 : -1];

#endif
