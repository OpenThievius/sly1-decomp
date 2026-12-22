/* SPDX-License-Identifier: CC0-1.0 */
/* The arccosine of a float (acosf). */
#include "math_error.h"
#include "functions/absolute_value.h"
#include "functions/arccosine.h"
#include "functions/arccosine_kernel.h"
#include "functions/errno.h"
#include "functions/error_hook.h"
#include "functions/error_mode.h"
#include "functions/is_not_a_number.h"

/* In radians, 0 to pi. A domain error outside -1 to 1. */
f32 Arccosine(f32 x)
{
    MathError error;
    f32 value = ArccosineKernel(x);

    if (g_mathErrorMode == MATH_ERROR_MODE_OFF || IsNotANumber(x)) {
        return value;
    }
    if (AbsoluteValue(x) > 1.0f) {
        error.kind = MATH_ERROR_DOMAIN;
        error.function = "acosf";
        error.errorCode = 0;
        error.firstArg = error.secondArg = (double)x;
        error.result = 0.0;
        if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY || !HandleMathError(&error)) {
            *GetErrorNumberAddress() = MATH_ERRNO_DOMAIN;
        }
        return FinishMathError(&error);
    }
    return value;
}
