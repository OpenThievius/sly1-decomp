/* SPDX-License-Identifier: CC0-1.0 */
/* The C library's error number. */
#include "common.h"
#include "library_state.h"
#include "functions/errno.h"
#include "functions/library_state.h"

/* Where the last error's number is (errno). */
s32* GetErrorNumberAddress(void)
{
    return &g_libraryState->error;
}
