// SPDX-License-Identifier: CC0-1.0
// The address of the first unnamed argument of a variadic function whose last named parameter is
// `last`, as the compiler's own va_start finds it: the EE's EABI passes the first eight arguments
// in 64-bit registers, and a variadic function's prologue stores those registers just below the
// arguments on the stack, so the unnamed ones start eight bytes per unnamed register before the
// stack arguments.
#ifndef VARARGS_H
#define VARARGS_H

// The bytes each argument takes in the saved register area and on the stack (a 64-bit register).
#define VA_SLOT_SIZE 8

// Takes the next argument, of type T, from a variadic list at ap (VA_START), as va_arg does.
#define VA_ARG_WORD(ap, T) (*(T*)((ap += VA_SLOT_SIZE) - VA_SLOT_SIZE))

#define VA_START(last) \
    ((char*)__builtin_next_arg(last) - (__builtin_args_info(2) >= 8 ? 0 : (8 - __builtin_args_info(2)) * 8))

#endif
