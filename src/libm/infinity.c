/* SPDX-License-Identifier: CC0-1.0 */
/* A double's positive infinity, which the checked functions return as an error's result. One of
 * the math library's files, built as C by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). This one holds only its constant. */
#include "libm.h"

const double g_mathInfinity = 1.0 / 0.0;
