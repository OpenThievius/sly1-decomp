// SPDX-License-Identifier: CC0-1.0
// A halfword, a word, a doubleword or a pointer at any address, read and written as a packed
// struct's member.
// The build's string and memory routines (src/asm/), the unwinder's reader of the frame tables
// (src/sdk/unwind.c), the IOP clients' readers of a reply (src/sdk/iop_file_client.cpp,
// iop_module_loader.cpp) and a few of the game's stores to the screen elements, the element stack
// and the memory card use them. C and C++.
#ifndef UNALIGNED_WORD_H
#define UNALIGNED_WORD_H

#include "common.h"

typedef struct UnalignedHalfword {
    u16 value;
} __attribute__((packed)) UnalignedHalfword;

typedef struct UnalignedWord {
    u32 value;
} __attribute__((packed)) UnalignedWord;

typedef struct UnalignedDword {
    u64 value;
} __attribute__((packed)) UnalignedDword;

typedef struct UnalignedPointer {
    void* value;            // of any type: each store writes a field of its own type
} __attribute__((packed)) UnalignedPointer;

// The value at p, and a store of v there, whatever p's alignment.
#define LOAD_WORD(p) (((const UnalignedWord*)(p))->value)
#define STORE_WORD(p, v) (((UnalignedWord*)(p))->value = (v))
#define LOAD_DWORD(p) (((const UnalignedDword*)(p))->value)
#define STORE_DWORD(p, v) (((UnalignedDword*)(p))->value = (v))
#define STORE_POINTER(p, v) (((UnalignedPointer*)(p))->value = (v))
// A copy of the word at src to dst, whatever their alignment.
#define COPY_WORD(dst, src) (*(UnalignedWord*)(dst) = *(const UnalignedWord*)(src))

#endif
