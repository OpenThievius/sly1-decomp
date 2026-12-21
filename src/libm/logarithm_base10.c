/* SPDX-License-Identifier: CC0-1.0 */
/* The checked base-10 logarithm of a float: the kernel's result, or a singularity at zero or a
 * domain error below it reported through the error hook. One of the math library's files, built as
 * C by the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv, docs/TOOLCHAIN.md). */
#include "libm.h"
#include "functions/errno.h"
#include "functions/error_hook.h"
#include "functions/error_mode.h"
#include "functions/infinity.h"
#include "functions/is_not_a_number.h"
#include "functions/logarithm_base10.h"
#include "functions/logarithm_base10_kernel.h"

/* The largest finite float, as a double. */
#define MATH_LARGEST_FLOAT 3.40282346638528859812e+38

/* Checked base-10 logarithm: runs LogarithmBase10Kernel, and for x <= 0 reports an error "log10f"
 * through the error hook (kind 2 for 0, kind 1 for a negative) and sets the error number (0x22 or
 * 0x21) unless the error mode is -1. */
f32 LogarithmBase10(f32 x)
{
    MathError error;
    f32 value = LogarithmBase10Kernel(x);

    if (g_mathErrorMode == MATH_ERROR_MODE_OFF || IsNotANumber(x)) {
        return value;
    }
    /* Zero or below: the error record, with the result the error mode asks for (the largest
     * negative float, or -infinity). */
    if (x <= 0.0f) {
        error.errorCode = 0;
        error.function = "log10f";
        error.firstArg = error.secondArg = (double)x;
        if (g_mathErrorMode == MATH_ERROR_MODE_FINITE) {
            error.result = -MATH_LARGEST_FLOAT;
        } else {
            error.result = -g_mathInfinity;
        }
        /* At zero a singularity; below it a domain error. */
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
    return value;
}
