/* SPDX-License-Identifier: CC0-1.0 */
/* The C library's abort. */
#include "functions/entry.h"
#include "functions/signal.h"

#define SIGNAL_ABORT 6
#define ABORT_EXIT_STATUS 1

/* Ends the program abnormally: raises the abort signal, and exits if a handler of it returns. */
void AbortProgram(void) __attribute__((noreturn));
void AbortProgram(void)
{
    for (;;) {
        RaiseSignal(SIGNAL_ABORT);
        ExitProgram(ABORT_EXIT_STATUS);
    }
}
