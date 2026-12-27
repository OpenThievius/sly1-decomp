/* SPDX-License-Identifier: CC0-1.0 */
/* The square root of a float (sqrtf). */
#include "math_error.h"
#include "functions/errno.h"
#include "functions/error_hook.h"
#include "functions/error_mode.h"
#include "functions/is_not_a_number.h"
#include "functions/square_root.h"
#include "functions/square_root_kernel.h"

/* A domain error below zero. */
f32 SquareRoot(f32 x)
{
    MathError error;
    f32 value = SquareRootKernel(x);

    if (g_mathErrorMode == MATH_ERROR_MODE_OFF || IsNotANumber(x)) {
        return value;
    }
    if (x < 0.0f) {
        error.kind = MATH_ERROR_DOMAIN;
        error.function = "sqrtf";
        error.errorCode = 0;
        error.firstArg = error.secondArg = (double)x;
        if (g_mathErrorMode == MATH_ERROR_MODE_FINITE) {
            error.result = 0.0;
        } else {
            error.result = 0.0 / 0.0;
        }
        if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY || !HandleMathError(&error)) {
            *GetErrorNumberAddress() = MATH_ERRNO_DOMAIN;
        }
        return FinishMathError(&error);
    }
    return value;
}
