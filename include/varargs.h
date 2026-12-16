// SPDX-License-Identifier: CC0-1.0
// The address of the first unnamed argument of a variadic function whose last named parameter is
// `last`, as the compiler's own va_start finds it: the EE's EABI passes the first eight arguments
// in 64-bit registers, and a variadic function's prologue stores those registers just below the
// arguments on the stack, so the unnamed ones start eight bytes per unnamed register before the
// stack arguments.
#ifndef VARARGS_H
#define VARARGS_H

#define VA_START(last) \
    ((char*)__builtin_next_arg(last) - (__builtin_args_info(2) >= 8 ? 0 : (8 - __builtin_args_info(2)) * 8))

#endif
