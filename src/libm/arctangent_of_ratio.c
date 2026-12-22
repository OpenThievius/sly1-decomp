/* SPDX-License-Identifier: CC0-1.0 */
/* The arctangent of y / x for floats (atan2f). */
#include "math_error.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/arctangent_of_ratio_kernel.h"
#include "functions/errno.h"
#include "functions/error_hook.h"
#include "functions/error_mode.h"
#include "functions/is_not_a_number.h"

/* In radians, -pi to pi, by the quadrant of the point (x, y). A domain error for two zeros. */
f32 ArctangentOfRatio(f32 y, f32 x)
{
    MathError error;
    f32 value = ArctangentOfRatioKernel(y, x);

    if (g_mathErrorMode == MATH_ERROR_MODE_OFF || IsNotANumber(x) || IsNotANumber(y)) {
        return value;
    }
    if (x == 0.0f && y == 0.0f) {
        error.firstArg = (double)y;
        error.secondArg = (double)x;
        error.kind = MATH_ERROR_DOMAIN;
        error.function = "atan2f";
        error.result = 0.0;
        error.errorCode = 0;
        if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY || !HandleMathError(&error)) {
            *GetErrorNumberAddress() = MATH_ERRNO_DOMAIN;
        }
        return FinishMathError(&error);
    }
    return value;
}
