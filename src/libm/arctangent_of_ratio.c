/* SPDX-License-Identifier: CC0-1.0 */
/* The checked arctangent of y / x for floats: the kernel's result, or a domain error for two
 * zeros reported through the error hook. One of the math library's files, each its own object
 * in retail (layout/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01
 * (config/cflags.tsv, docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "libm.h"

f32 ArctangentOfRatioKernel(f32 y, f32 x);

/* Checked two-argument arctangent (atan2 of y, x): runs ArctangentOfRatioKernel, and for x = y =
 * 0 reports a domain error "atan2f" through the error hook and sets the error number (0x21)
 * unless the error mode is -1. */
f32 ArctangentOfRatio(f32 y, f32 x)
{
    MathError report;
    f32 value = ArctangentOfRatioKernel(y, x);

    if (g_mathErrorMode == MATH_ERROR_MODE_OFF || IsNotANumber(x) || IsNotANumber(y)) {
        return value;
    }
    if (x == 0.0f && y == 0.0f) {
        report.firstArg = (double)y;
        report.secondArg = (double)x;
        report.kind = MATH_ERROR_DOMAIN;
        report.function = "atan2f";
        report.result = 0.0;
        report.errorCode = 0;
        if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY || !HandleMathError(&report)) {
            *GetErrorNumberAddress() = MATH_ERRNO_DOMAIN;
        }
        if (report.errorCode != 0) {
            *GetErrorNumberAddress() = report.errorCode;
        }
        return (f32)report.result;
    }
    return value;
}
