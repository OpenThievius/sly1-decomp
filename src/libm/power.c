/* SPDX-License-Identifier: CC0-1.0 */
/* The checked power x ** y of floats: the kernel's result, or a domain, singularity, overflow or
 * underflow error reported through the error hook. One of the math library's files, built as C by
 * the Linux cc1 of 2.9-ee-991111-01 (config/cflags.tsv, docs/TOOLCHAIN.md). */
#include "libm.h"
#include "math_constants.h"
#include "functions/errno.h"
#include "functions/error_hook.h"
#include "functions/error_mode.h"
#include "functions/infinity.h"
#include "functions/is_finite.h"
#include "functions/is_not_a_number.h"
#include "functions/power.h"
#include "functions/power_kernel.h"
#include "functions/round_to_integer.h"

/* Fills the error report's kind, function name, argument copies and no error code. */
static __inline__ void StartReport(MathError* report, int kind, f32 x, f32 y)
{
    report->kind = kind;
    report->function = "powf";
    report->errorCode = 0;
    report->firstArg = (double)x;
    report->secondArg = (double)y;
}

/* Sets the error number the error hook chose, if any, and gives the report's result. */
static __inline__ f32 FinishReport(MathError* report)
{
    if (report->errorCode != 0) {
        *GetErrorNumberAddress() = report->errorCode;
    }
    return (f32)report->result;
}

/* Checked x to the power y: runs PowerKernel and reports through the error hook ("powf") the 0 to
 * the power 0 case (result 1), a zero base with a negative power (-infinity, a domain error), a
 * finite overflow to infinity (sign from x and an odd y), a finite underflow to 0 and a negative
 * base with a non-integer power (NaN); sets the error number (MATH_ERRNO_DOMAIN or
 * MATH_ERRNO_RANGE) as the others do. */
f32 Power(f32 x, f32 y)
{
    f32 value = PowerKernel(x, y);
    MathError report;

    /* Errors are off, or y is NaN: the kernel's result as it is */
    if (g_mathErrorMode == MATH_ERROR_MODE_OFF || IsNotANumber(y)) {
        return value;
    }
    if (IsNotANumber(x)) {
        /* NaN to the power 0: 1 in mode 2, else a domain error whose result is the NaN */
        if (y == 0.0f) {
            StartReport(&report, MATH_ERROR_DOMAIN, x, y);
            report.result = (double)x;
            if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY) {
                report.result = 1.0;
            } else if (!HandleMathError(&report)) {
                *GetErrorNumberAddress() = MATH_ERRNO_DOMAIN;
            }
            return FinishReport(&report);
        }
        return value;
    }
    if (x == 0.0f) {
        /* 0 to the power 0: 1 unless the mode is 0, where it is a domain error with result 0 */
        if (y == 0.0f) {
            StartReport(&report, MATH_ERROR_DOMAIN, x, y);
            report.result = 0.0;
            if (g_mathErrorMode != 0) {
                report.result = 1.0;
            } else if (!HandleMathError(&report)) {
                *GetErrorNumberAddress() = MATH_ERRNO_DOMAIN;
            }
            return FinishReport(&report);
        }
        /* 0 to a negative power: a domain error, -infinity (0 in mode 0) */
        if (IsFinite(y) && y < 0.0f) {
            StartReport(&report, MATH_ERROR_DOMAIN, x, y);
            if (g_mathErrorMode == 0) {
                report.result = 0.0;
            } else {
                report.result = -g_mathInfinity;
            }
            if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY || !HandleMathError(&report)) {
                *GetErrorNumberAddress() = MATH_ERRNO_DOMAIN;
            }
            return FinishReport(&report);
        }
        return value;
    }
    /* Finite arguments with an infinite or NaN result */
    if (!IsFinite(value) && IsFinite(x) && IsFinite(y)) {
        if (IsNotANumber(value)) {
            /* A NaN result (a negative base, a non-integer power): a domain error */
            StartReport(&report, MATH_ERROR_DOMAIN, x, y);
            if (g_mathErrorMode == 0) {
                report.result = 0.0;
            } else {
                report.result = 0.0 / 0.0;
            }
            if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY || !HandleMathError(&report)) {
                *GetErrorNumberAddress() = MATH_ERRNO_DOMAIN;
            }
        } else {
            /* Overflow: the largest float (mode 0) or infinity, negative for a negative x and
             * an odd y (half of y not a whole number) */
            StartReport(&report, MATH_ERROR_OVERFLOW, x, y);
            if (g_mathErrorMode == 0) {
                report.result = F32_MAX;
                y *= 0.5;
                if ((double)x < 0.0 && RoundToInteger((double)y) != (double)y) {
                    report.result = -F32_MAX;
                }
            } else {
                report.result = g_mathInfinity;
                y *= 0.5;
                if ((double)x < 0.0 && RoundToInteger((double)y) != (double)y) {
                    report.result = -g_mathInfinity;
                }
            }
            if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY || !HandleMathError(&report)) {
                *GetErrorNumberAddress() = MATH_ERRNO_RANGE;
            }
        }
        return FinishReport(&report);
    }
    /* Underflow to 0 from finite arguments */
    if (value == 0.0f && IsFinite(x) && IsFinite(y)) {
        StartReport(&report, MATH_ERROR_UNDERFLOW, x, y);
        report.result = 0.0;
        if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY || !HandleMathError(&report)) {
            *GetErrorNumberAddress() = MATH_ERRNO_RANGE;
        }
        return FinishReport(&report);
    }
    return value;
}
