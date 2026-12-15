/* SPDX-License-Identifier: CC0-1.0 */
/* The C library's abort: raises SIGABRT and leaves the program with status 1. */
#include "common.h"
#include "functions/entry.h"
#include "functions/signal.h"

#define SIGABRT 6           /* the C library's abort signal number */
#define ABORT_EXIT_STATUS 1 /* the exit status abort leaves with */

/* Raises SIGABRT and then exits with status 1, in an endless loop (exit does not return); the
 * runtime's default terminate hook (AbortOnTerminate) calls it. */
void AbortProgram(void) __attribute__((noreturn));
void AbortProgram(void)
{
    for (;;) {
        RaiseSignal(SIGABRT);
        ExitProgram(ABORT_EXIT_STATUS);
    }
}
