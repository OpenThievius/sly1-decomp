// SPDX-License-Identifier: CC0-1.0
// What the record of a thrown exception begins with: how a search for its handler tells whether a
// handler takes it. src/sdk/exception.cpp makes the records of C++ exceptions; the search, in
// src/sdk/throw.c, knows no more of them than this. C and C++.
#ifndef EXCEPTION_RECORD_H
#define EXCEPTION_RECORD_H

#include "common.h"

struct ExceptionRecordHeader;

// Whether an exception's handler is one of a type. The type is a handler span's; the table is the one
// the span is in, or null.
typedef s32 (*ExceptionMatchFn)(struct ExceptionRecordHeader* self, void* type, void* table);

typedef struct ExceptionRecordHeader {
    ExceptionMatchFn match;
    s16 language;           // EXCEPTION_LANGUAGE_CXX
    s16 version;            // of the record's layout
} ExceptionRecordHeader;

// The language of a record and of a handler span table: a C++ handler takes only C++ exceptions.
#define EXCEPTION_LANGUAGE_CXX 4

// The argument of the destructors run for a throw: destroy the object but do not free it.
#define DESTROY_ONLY 2

#endif
