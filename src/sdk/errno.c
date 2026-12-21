/* SPDX-License-Identifier: CC0-1.0 */
/* Where the C library's error number is: the first word of its state record, which
 * g_libraryState points to. C, built by the Linux cc1 of 2.9-ee-991111 (config/cflags.tsv,
 * docs/TOOLCHAIN.md). */
#include "common.h"
#include "library_state.h"
#include "functions/errno.h"
#include "functions/library_state.h"

/* The address of the C library's error number: the first word of the state record that
 * g_libraryState points to. The math library stores 0x21 (domain) or 0x22 (range) through it. */
s32* GetErrorNumberAddress(void)
{
    return &g_libraryState->error;
}
