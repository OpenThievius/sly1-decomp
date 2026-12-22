// SPDX-License-Identifier: CC0-1.0
// The table the compiler writes of a function's handlers: the spans of code they guard, an inner one
// before those around it. C and C++.
#ifndef HANDLER_SPAN_TABLE_H
#define HANDLER_SPAN_TABLE_H

#include "common.h"

typedef struct HandlerSpan {
    u32 start;              // the code guarded; HANDLER_SPAN_END in the entry after the last
    u32 end;
    s32 handler;            // the address to continue at
    void* type;             // what the exception's match is given: a function that returns the type a catch
                            // clause takes; NULL for a cleanup, which runs for any exception
} HandlerSpan;

#define HANDLER_SPAN_END 0xFFFFFFFFu

typedef struct HandlerSpanTable {
    u32 marker;             // HANDLER_SPAN_TABLE_MARKER
    s16 language;           // that of the code: EXCEPTION_LANGUAGE_CXX
    HandlerSpan spans[1];
} HandlerSpanTable;

// Tells a handler span table from the older kind of table, a list of ranges, which has no marker.
#define HANDLER_SPAN_TABLE_MARKER 0xFFFFFFFEu

#endif
