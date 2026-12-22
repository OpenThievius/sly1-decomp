// SPDX-License-Identifier: CC0-1.0
// Values at any address, whatever its alignment. C and C++.
#ifndef UNALIGNED_WORD_H
#define UNALIGNED_WORD_H

#include "common.h"

typedef struct UnalignedHalfword {
    u16 value;
} __attribute__((packed)) UnalignedHalfword;

typedef struct UnalignedWord {
    u32 value;
} __attribute__((packed)) UnalignedWord;

typedef struct UnalignedFloat {
    float value;
} __attribute__((packed)) UnalignedFloat;

typedef struct UnalignedDword {
    u64 value;
} __attribute__((packed)) UnalignedDword;

typedef struct UnalignedPointer {
    void* value;
} __attribute__((packed)) UnalignedPointer;

#define LOAD_WORD(p) (((const UnalignedWord*)(p))->value)
#define STORE_WORD(p, v) (((UnalignedWord*)(p))->value = (v))
#define STORE_FLOAT(p, v) (((UnalignedFloat*)(p))->value = (v))
#define LOAD_DWORD(p) (((const UnalignedDword*)(p))->value)
#define STORE_DWORD(p, v) (((UnalignedDword*)(p))->value = (v))
#define STORE_POINTER(p, v) (((UnalignedPointer*)(p))->value = (v))
#define COPY_WORD(dst, src) (*(UnalignedWord*)(dst) = *(const UnalignedWord*)(src))

#endif
