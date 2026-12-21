/* SPDX-License-Identifier: CC0-1.0 */
/* The checked remainder of x / y for floats: the kernel's result, or a domain error for a zero
 * divisor reported through the error hook. One of the math library's files, built as C by the
 * Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv, docs/TOOLCHAIN.md). */
#include "libm.h"
#include "functions/errno.h"
#include "functions/error_hook.h"
#include "functions/error_mode.h"
#include "functions/float_remainder.h"
#include "functions/float_remainder_kernel.h"
#include "functions/is_not_a_number.h"

/* Checked remainder of x / y with the sign of x (fmod): runs FloatRemainderKernel, and for y = 0
 * reports a domain error "fmodf" through the error hook (result x in mode 0, else NaN) and sets
 * the error number (0x21) unless the error mode is -1. */
f32 FloatRemainder(f32 x, f32 y)
{
    MathError error;
    f32 value = FloatRemainderKernel(x, y);

    /* Nothing to report when errors are off or an argument is NaN */
    if (g_mathErrorMode == MATH_ERROR_MODE_OFF || IsNotANumber(y) || IsNotANumber(x)) {
        return value;
    }
    /* A zero divisor is a domain error */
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
        if (error.errorCode != 0) {
            *GetErrorNumberAddress() = error.errorCode;
        }
        return (f32)error.result;
    }
    return value;
}
