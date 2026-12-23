// SPDX-License-Identifier: CC0-1.0
// Types every source file uses.
#ifndef COMMON_H
#define COMMON_H

typedef signed char s8;
typedef unsigned char u8;
typedef signed short s16;
typedef unsigned short u16;
typedef signed int s32;
typedef unsigned int u32;
// By machine mode, since `long` and `long long` are 64 and 128 bits on the PS2 but not elsewhere.
typedef signed int s64 __attribute__((mode(DI)));
typedef unsigned int u64 __attribute__((mode(DI)));
typedef float f32;

// Integers that hold an address, for what carries a pointer in some uses and a number in others.
typedef s32 sptr;
typedef u32 uptr;

// A member's offset in bytes, as in <stddef.h>.
#ifndef offsetof
#define offsetof(type, member) ((uptr)&((type*)0)->member)
#endif

#ifndef NULL
#define NULL 0
#endif

#define ARRAY_COUNT(array) (sizeof(array) / sizeof((array)[0]))

// The priority of a file's static initializers when none is set.
#define STATIC_INIT_DEFAULT_PRIORITY 0xFFFF

#endif
