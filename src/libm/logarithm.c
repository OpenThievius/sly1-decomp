/* SPDX-License-Identifier: CC0-1.0 */
/* The checked natural logarithm of a float: the kernel's result, or a singularity at zero or a
 * domain error below it reported through the error hook. One of the math library's files, each
 * its own object in retail (config/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01
 * (config/cflags.tsv, docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "libm.h"

f32 LogarithmKernel(f32 x);

/* Checked natural logarithm: runs LogarithmKernel, and for x <= 0 reports an error "logf" through
 * the error hook (kind 2, a range error with result -infinity, for 0; kind 1, a domain error, for
 * a negative) and sets the error number (0x22 or 0x21) unless the error mode is -1. */
f32 Logarithm(f32 x)
{
    MathError error;
    f32 value = LogarithmKernel(x);

    /* Only x <= 0 is an error, and nothing is reported when errors are off */
    if (g_mathErrorMode == -1 || IsNotANumber(x) || x > 0.0f) {
        return value;
    }
    /* Mode 0 answers the largest negative float, the others -infinity */
    error.errorCode = 0;
    error.function = "logf";
    error.firstArg = error.secondArg = (double)x;
    if (g_mathErrorMode == 0) {
        error.result = -3.40282346638528859812e+38;
    } else {
        error.result = -g_mathInfinity;
    }
    /* Zero is a range error (pole), a negative a domain error */
    if (x == 0.0f) {
        error.kind = 2;
        if (g_mathErrorMode == 2) {
            *GetErrorNumberAddress() = 0x22;
        } else if (!HandleMathError(&error)) {
            *GetErrorNumberAddress() = 0x21;
        }
    } else {
        error.kind = 1;
        if (g_mathErrorMode == 2 || !HandleMathError(&error)) {
            *GetErrorNumberAddress() = 0x21;
        }
    }
    if (error.errorCode != 0) {
        *GetErrorNumberAddress() = error.errorCode;
    }
    return (f32)error.result;
}
