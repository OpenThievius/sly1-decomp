// SPDX-License-Identifier: CC0-1.0
// The first words of the C++ runtime's record of a thrown exception: the function that tests
// whether a handler takes it, then its kind and subkind. src/sdk/exception.cpp makes the record
// (PushThrownException; its ThrownException starts with these words); src/sdk/throw.c calls the
// matcher of the exception in flight (ActiveExceptionMatches, FindHandlerInSpanTable) and reads
// the kind and subkind (GetExceptionRecordKind, GetExceptionRecordSubkind). C and C++. Written
// for this project from the game's code.
#ifndef EXCEPTION_RECORD_H
#define EXCEPTION_RECORD_H

#include "common.h"

typedef struct ExceptionRecordHeader {
    // 0x00: asks whether the record matches a handler's type, given the handler span table
    // searched (include/handler_span_table.h) or 0 (MatchPendingThrowType)
    s32 (*match)(struct ExceptionRecordHeader* self, void* type, void* table);
    s16 kind;       // 0x04: 4 for an exception this runtime threw [inference: a C++ exception]
    s16 subkind;    // 0x06: 1 [inference: the record layout's revision]
} ExceptionRecordHeader;

#endif
