/* SPDX-License-Identifier: CC0-1.0 */
/* The C library's copy of a string of at most n bytes (CopyStringBounded), its own object after
 * the signals' system calls: assembly written by hand (it moves 16 bytes at a time with the
 * EE's 128-bit instructions), so the file includes the routine as it stands
 * (include/asm_func.h, matching/docs/ASM_CLASSIFICATION.md). Written for this project. */
#include "asm_func.h"

ASM_FUNC(func_00201720);
