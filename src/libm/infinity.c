/* SPDX-License-Identifier: CC0-1.0 */
/* A double's positive infinity, which the checked functions return as an error's result. One
 * of the math library's files, each its own object (layout/us/files.tsv): this one has no code,
 * only its constant, between the tangent kernel's and the error mode's in .rodata. Written for
 * this project from the game's data. */
#include "libm.h"

const double g_mathInfinity = 1.0 / 0.0;
