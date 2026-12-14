// SPDX-License-Identifier: CC0-1.0
// A handler span table, one of the C++ runtime's unwind table entries: the marker word, a kind,
// then the spans of code with their handlers, ended by one whose start is 0xFFFFFFFF.
// FindHandlerInSpanTable (src/sdk/throw.c) walks the spans and hands the table to the matcher of
// the exception in flight, which takes only a table of its own kind (MatchPendingThrowType,
// src/sdk/exception.cpp). C and C++. Written for this project from the game's code.
#ifndef HANDLER_SPAN_TABLE_H
#define HANDLER_SPAN_TABLE_H

#include "common.h"

// An entry of a handler span table: the code range it covers, its handler, and the handler's
// type function, which the matcher is given (0 for a cleanup).
typedef struct HandlerSpan {
    u32 lo;                 // 0x00
    u32 hi;                 // 0x04
    s32 value;              // 0x08
    void* typeFn;           // 0x0C: the handler's type function, handed to the matcher as its type (a C++
                            //       handler's: MatchPendingThrowType calls it for the type_info it takes); 0 for a
                            //       cleanup. void*: the matcher's type word (ExceptionRecordHeader::match) is untyped,
                            //       and ActiveExceptionMatches passes its own there
} HandlerSpan;

typedef struct HandlerSpanTable {
    u32 marker;             // 0x00: 0xFFFFFFFE, which tells a span table from a range table
    s16 kind;               // 0x04: the exceptions its handlers take: 4 for the C++ runtime's own
    u8 pad06[2];
    HandlerSpan spans[1];   // 0x08
} HandlerSpanTable;

#endif
