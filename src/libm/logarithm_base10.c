/* SPDX-License-Identifier: CC0-1.0 */
/* The base-10 logarithm of a float (log10f). */
#include "math_error.h"
#include "math_constants.h"
#include "functions/errno.h"
#include "functions/error_hook.h"
#include "functions/error_mode.h"
#include "functions/infinity.h"
#include "functions/is_not_a_number.h"
#include "functions/logarithm_base10.h"
#include "functions/logarithm_base10_kernel.h"

/* A singularity at zero, and a domain error below. */
f32 LogarithmBase10(f32 x)
{
    MathError error;
    f32 value = LogarithmBase10Kernel(x);

    if (g_mathErrorMode == MATH_ERROR_MODE_OFF || IsNotANumber(x)) {
        return value;
    }
    if (x <= 0.0f) {
        error.errorCode = 0;
        error.function = "log10f";
        error.firstArg = error.secondArg = (double)x;
        if (g_mathErrorMode == MATH_ERROR_MODE_FINITE) {
            error.result = -F32_MAX;
        } else {
            error.result = -g_mathInfinity;
        }
        if (x == 0.0f) {
            error.kind = MATH_ERROR_SINGULARITY;
            if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY) {
                *GetErrorNumberAddress() = MATH_ERRNO_RANGE;
            } else if (!HandleMathError(&error)) {
                *GetErrorNumberAddress() = MATH_ERRNO_DOMAIN;
            }
        } else {
            error.kind = MATH_ERROR_DOMAIN;
            if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY || !HandleMathError(&error)) {
                *GetErrorNumberAddress() = MATH_ERRNO_DOMAIN;
            }
        }
        return FinishMathError(&error);
    }
    return value;
}
