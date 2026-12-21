/* SPDX-License-Identifier: CC0-1.0 */
/* The checked arcsine of a float: the kernel's result, or a domain error reported through the
 * error hook. One of the math library's files, built as C by the Linux cc1 of 2.9-ee-991111-01
 * (config/cflags.tsv, docs/TOOLCHAIN.md). */
#include "libm.h"
#include "functions/absolute_value.h"
#include "functions/arcsine.h"
#include "functions/arcsine_kernel.h"
#include "functions/errno.h"
#include "functions/error_hook.h"
#include "functions/error_mode.h"
#include "functions/is_not_a_number.h"

/* Checked arcsine in radians: runs ArcsineKernel, and for |x| > 1 (not NaN) reports a domain
 * error "asinf" through the error hook and sets the error number (0x21) unless the error mode is
 * -1. */
f32 Arcsine(f32 x)
{
    MathError error;
    f32 value = ArcsineKernel(x);

    if (g_mathErrorMode == MATH_ERROR_MODE_OFF || IsNotANumber(x)) {
        return value;
    }
    if (AbsoluteValue(x) > 1.0f) {
        error.kind = MATH_ERROR_DOMAIN;
        error.function = "asinf";
        error.errorCode = 0;
        error.firstArg = error.secondArg = (double)x;
        error.result = 0.0;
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
