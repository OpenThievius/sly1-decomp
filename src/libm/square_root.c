/* SPDX-License-Identifier: CC0-1.0 */
/* The checked square root of a float: the kernel's result, or a domain error below zero reported
 * through the error hook. One of the math library's files, built as C by the Linux cc1 of
 * 2.9-ee-991111-01 (config/cflags.tsv, docs/TOOLCHAIN.md). */
#include "libm.h"
#include "functions/errno.h"
#include "functions/error_hook.h"
#include "functions/error_mode.h"
#include "functions/is_not_a_number.h"
#include "functions/square_root.h"
#include "functions/square_root_kernel.h"

/* Checked square root: runs SquareRootKernel, and for x < 0 reports a domain error "sqrtf"
 * through the error hook (result 0 in mode 0, else NaN) and sets the error number (0x21) unless
 * the error mode is -1. */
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
        if (error.errorCode != 0) {
            *GetErrorNumberAddress() = error.errorCode;
        }
        return (f32)error.result;
    }
    return value;
}
