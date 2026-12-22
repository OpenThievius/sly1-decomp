/* SPDX-License-Identifier: CC0-1.0 */
/* The remainder of x / y for floats (fmodf). */
#include "math_error.h"
#include "functions/errno.h"
#include "functions/error_hook.h"
#include "functions/error_mode.h"
#include "functions/float_remainder.h"
#include "functions/float_remainder_kernel.h"
#include "functions/is_not_a_number.h"

/* The remainder has the sign of x. A domain error when y is zero. */
f32 FloatRemainder(f32 x, f32 y)
{
    MathError error;
    f32 value = FloatRemainderKernel(x, y);

    if (g_mathErrorMode == MATH_ERROR_MODE_OFF || IsNotANumber(y) || IsNotANumber(x)) {
        return value;
    }
    if (y == 0.0f) {
        error.kind = MATH_ERROR_DOMAIN;
        error.function = "fmodf";
        error.errorCode = 0;
        error.firstArg = (double)x;
        error.secondArg = (double)y;
        if (g_mathErrorMode == MATH_ERROR_MODE_FINITE) {
            error.result = (double)x;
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
