/* SPDX-License-Identifier: CC0-1.0 */
/* The checked natural logarithm of a float: the kernel's result, or a singularity at zero or a
 * domain error below it reported through the error hook. One of the math library's files. */
#include "libm.h"
#include "math_constants.h"
#include "functions/errno.h"
#include "functions/error_hook.h"
#include "functions/error_mode.h"
#include "functions/infinity.h"
#include "functions/is_not_a_number.h"
#include "functions/logarithm.h"
#include "functions/logarithm_kernel.h"

/* Checked natural logarithm: runs LogarithmKernel, and for x <= 0 reports an error "logf" through
 * the error hook (kind 2, a range error with result -infinity, for 0; kind 1, a domain error, for
 * a negative) and sets the error number (0x22 or 0x21) unless the error mode is -1. */
f32 Logarithm(f32 x)
{
    MathError error;
    f32 value = LogarithmKernel(x);

    /* Only x <= 0 is an error, and nothing is reported when errors are off */
    if (g_mathErrorMode == MATH_ERROR_MODE_OFF || IsNotANumber(x) || x > 0.0f) {
        return value;
    }
    /* Mode 0 answers the largest negative float, the others -infinity */
    error.errorCode = 0;
    error.function = "logf";
    error.firstArg = error.secondArg = x;
    if (g_mathErrorMode == 0) {
        error.result = -F32_MAX;
    } else {
        error.result = -g_mathInfinity;
    }
    /* Zero is a range error (pole), a negative a domain error */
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
    if (error.errorCode != 0) {
        *GetErrorNumberAddress() = error.errorCode;
    }
    return (f32)error.result;
}
