/* SPDX-License-Identifier: CC0-1.0 */
/* The C library's abort: raise signal 6 and leave with status 1, its own object in retail, the
 * first of the C library's after the C++ runtime. C, built by the Linux cc1 of 2.9-ee-991111
 * (config/cflags.tsv, docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "common.h"

#define SIGABRT 6           /* the C library's abort signal number */
#define ABORT_EXIT_STATUS 1 /* the exit status abort leaves with */

s32 RaiseSignal(s32 sig);
void ExitProgram(s32 status);

/* Raises SIGABRT and then exits with status 1, in an endless loop (exit does not return); the
 * runtime's default terminate hook (AbortOnTerminate) calls it. */
void AbortProgram(void)
{
    for (;;) {
        RaiseSignal(SIGABRT);
        ExitProgram(ABORT_EXIT_STATUS);
    }
}
