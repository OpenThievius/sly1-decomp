/* SPDX-License-Identifier: CC0-1.0 */
/* The math library's error mode, which the checked functions read (libm.h): the game's math
 * errors go to the hook (HandleMathError), and the error number is set when it declines. One of the
 * math library's files, each its own object in retail (layout/us/files.tsv): this one has no
 * code, only its constant, between the infinity's and the rounding function's in .rodata. C,
 * built by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv, docs/TOOLCHAIN.md). Written
 * for this project from retail's data. */
#include "libm.h"

const s32 g_mathErrorMode = MATH_ERROR_MODE_HOOK;
