/* SPDX-License-Identifier: CC0-1.0 */
/* The hook that a program can replace to handle the math library's errors. */
#include "math_error.h"
#include "functions/error_hook.h"

/* Returns whether the error was handled. This one handles none. */
s32 HandleMathError(MathError* error)
{
    if (error->firstArg != error->firstArg) {
        return 0;
    }
    return 0;
}
