/* SPDX-License-Identifier: CC0-1.0 */
/* The checked power x ** y of floats: the kernel's result, or a domain, singularity, overflow
 * or underflow error reported through the error hook. One of the math library's files, each its
 * own object in retail (config/us/files.tsv). C, built by the Linux cc1 of 2.9-ee-991111-01
 * (config/cflags.tsv, docs/TOOLCHAIN.md). Written for this project from retail's code. */
#include "libm.h"

f32 PowerKernel(f32 x, f32 y);

/* Checked x to the power y: runs PowerKernel and reports through the error hook ("powf") the 0 to
 * the power 0 case (result 1), a zero base with a negative power (-infinity, kind 1), a finite
 * overflow to infinity (kind 3, sign from x and an odd y), a finite underflow to 0 (kind 4) and a
 * negative base with a non-integer power (NaN); sets the error number (0x21 or 0x22) as the
 * others do. */
f32 Power(f32 x, f32 y)
{
    f32 value = PowerKernel(x, y);
    MathError report;

    /* Errors are off, or y is NaN: the kernel's result as it is */
    if (g_mathErrorMode == -1 || IsNotANumber(y)) {
        return value;
    }
    if (IsNotANumber(x)) {
        /* NaN to the power 0: 1 in mode 2, else a domain error whose result is the NaN */
        if (y == 0.0f) {
            report.kind = 1;
            report.function = "powf";
            report.errorCode = 0;
            report.firstArg = (double)x;
            report.secondArg = (double)y;
            report.result = (double)x;
            if (g_mathErrorMode == 2) {
                report.result = 1.0;
            } else if (!HandleMathError(&report)) {
                *GetErrorNumberAddress() = 0x21;
            }
            if (report.errorCode != 0) {
                *GetErrorNumberAddress() = report.errorCode;
            }
            return (f32)report.result;
        }
        return value;
    }
    if (x == 0.0f) {
        /* 0 to the power 0: 1 unless the mode is 0, where it is a domain error with result 0 */
        if (y == 0.0f) {
            report.kind = 1;
            report.function = "powf";
            report.errorCode = 0;
            report.firstArg = (double)x;
            report.secondArg = (double)y;
            report.result = 0.0;
            if (g_mathErrorMode != 0) {
                report.result = 1.0;
            } else if (!HandleMathError(&report)) {
                *GetErrorNumberAddress() = 0x21;
            }
            if (report.errorCode != 0) {
                *GetErrorNumberAddress() = report.errorCode;
            }
            return (f32)report.result;
        }
        /* 0 to a negative power: a domain error, -infinity (0 in mode 0) */
        if (IsFinite(y) && y < 0.0f) {
            report.kind = 1;
            report.function = "powf";
            report.errorCode = 0;
            report.firstArg = (double)x;
            report.secondArg = (double)y;
            if (g_mathErrorMode == 0) {
                report.result = 0.0;
            } else {
                report.result = -g_mathInfinity;
            }
            if (g_mathErrorMode == 2 || !HandleMathError(&report)) {
                *GetErrorNumberAddress() = 0x21;
            }
            if (report.errorCode != 0) {
                *GetErrorNumberAddress() = report.errorCode;
            }
            return (f32)report.result;
        }
        return value;
    }
    /* Finite arguments with an infinite or NaN result */
    if (!IsFinite(value) && IsFinite(x) && IsFinite(y)) {
        if (IsNotANumber(value)) {
            /* A NaN result (a negative base, a non-integer power): a domain error */
            report.kind = 1;
            report.function = "powf";
            report.errorCode = 0;
            report.firstArg = (double)x;
            report.secondArg = (double)y;
            if (g_mathErrorMode == 0) {
                report.result = 0.0;
            } else {
                report.result = 0.0 / 0.0;
            }
            if (g_mathErrorMode == 2 || !HandleMathError(&report)) {
                *GetErrorNumberAddress() = 0x21;
            }
        } else {
            /* Overflow: the largest float (mode 0) or infinity, negative for a negative x and
             * an odd y */
            report.kind = 3;
            report.function = "powf";
            report.errorCode = 0;
            report.firstArg = (double)x;
            report.secondArg = (double)y;
            if (g_mathErrorMode == 0) {
                report.result = 3.40282346638528859812e+38;
                y *= 0.5;
                if ((double)x < 0.0 && RoundToInteger((double)y) != (double)y) {
                    report.result = -3.40282346638528859812e+38;
                }
            } else {
                report.result = g_mathInfinity;
                y *= 0.5;
                if ((double)x < 0.0 && RoundToInteger((double)y) != (double)y) {
                    report.result = -g_mathInfinity;
                }
            }
            if (g_mathErrorMode == 2 || !HandleMathError(&report)) {
                *GetErrorNumberAddress() = 0x22;
            }
        }
        if (report.errorCode != 0) {
            *GetErrorNumberAddress() = report.errorCode;
        }
        return (f32)report.result;
    }
    /* Underflow to 0 from finite arguments */
    if (value == 0.0f && IsFinite(x) && IsFinite(y)) {
        report.kind = 4;
        report.function = "powf";
        report.errorCode = 0;
        report.firstArg = (double)x;
        report.secondArg = (double)y;
        report.result = 0.0;
        if (g_mathErrorMode == 2 || !HandleMathError(&report)) {
            *GetErrorNumberAddress() = 0x22;
        }
        if (report.errorCode != 0) {
            *GetErrorNumberAddress() = report.errorCode;
        }
        return (f32)report.result;
    }
    return value;
}
