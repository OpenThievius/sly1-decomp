// SPDX-License-Identifier: CC0-1.0
// Variadic arguments by hand. A variadic function saves its first eight arguments, which come in 64-bit
// registers, just below those on the stack, so the unnamed ones are an array of eight-byte slots.
#ifndef VARARGS_H
#define VARARGS_H

#define VA_SLOT_SIZE 8

// The next argument, of type T, of the list in the variable ap (a VA_START).
#define VA_ARG_WORD(ap, T) (ap += VA_SLOT_SIZE, *(T*)(ap - VA_SLOT_SIZE))

// The first unnamed argument after the parameter `last`.
#define VA_START(last) \
    ((char*)__builtin_next_arg(last) - (__builtin_args_info(2) >= 8 ? 0 : (8 - __builtin_args_info(2)) * VA_SLOT_SIZE))

#endif
