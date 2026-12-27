/* SPDX-License-Identifier: CC0-1.0 */
/* The power x ** y of floats (powf). */
#include "math_error.h"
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

/* Fills in all but the result. */
static __inline__ void StartError(MathError* error, s32 kind, f32 x, f32 y)
{
    error->kind = kind;
    error->function = "powf";
    error->errorCode = 0;
    error->firstArg = (double)x;
    error->secondArg = (double)y;
}

/* The errors are a zero base with a zero or negative power, a negative base with a fractional power, an
 * overflow and an underflow. */
f32 Power(f32 x, f32 y)
{
    f32 value = PowerKernel(x, y);
    MathError error;

    if (g_mathErrorMode == MATH_ERROR_MODE_OFF || IsNotANumber(y)) {
        return value;
    }
    if (IsNotANumber(x)) {
        /* A NaN to the power 0 is 1, or the NaN when the hook is called. */
        if (y == 0.0f) {
            StartError(&error, MATH_ERROR_DOMAIN, x, y);
            error.result = (double)x;
            if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY) {
                error.result = 1.0;
            } else if (!HandleMathError(&error)) {
                *GetErrorNumberAddress() = MATH_ERRNO_DOMAIN;
            }
            return FinishMathError(&error);
        }
        return value;
    }
    if (x == 0.0f) {
        /* 0 to the power 0 is 1, or an error with a finite result, 0. */
        if (y == 0.0f) {
            StartError(&error, MATH_ERROR_DOMAIN, x, y);
            error.result = 0.0;
            if (g_mathErrorMode != MATH_ERROR_MODE_FINITE) {
                error.result = 1.0;
            } else if (!HandleMathError(&error)) {
                *GetErrorNumberAddress() = MATH_ERRNO_DOMAIN;
            }
            return FinishMathError(&error);
        }
        /* 0 to a negative power. */
        if (IsFinite(y) && y < 0.0f) {
            StartError(&error, MATH_ERROR_DOMAIN, x, y);
            if (g_mathErrorMode == MATH_ERROR_MODE_FINITE) {
                error.result = 0.0;
            } else {
                error.result = -g_mathInfinity;
            }
            if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY || !HandleMathError(&error)) {
                *GetErrorNumberAddress() = MATH_ERRNO_DOMAIN;
            }
            return FinishMathError(&error);
        }
        return value;
    }
    if (!IsFinite(value) && IsFinite(x) && IsFinite(y)) {
        if (IsNotANumber(value)) {
            /* A negative number to a fractional power. */
            StartError(&error, MATH_ERROR_DOMAIN, x, y);
            if (g_mathErrorMode == MATH_ERROR_MODE_FINITE) {
                error.result = 0.0;
            } else {
                error.result = 0.0 / 0.0;
            }
            if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY || !HandleMathError(&error)) {
                *GetErrorNumberAddress() = MATH_ERRNO_DOMAIN;
            }
        } else {
            /* An overflow, negative for a negative number to an odd power (half of y has a fraction). */
            StartError(&error, MATH_ERROR_OVERFLOW, x, y);
            if (g_mathErrorMode == MATH_ERROR_MODE_FINITE) {
                error.result = F32_MAX;
                y *= 0.5;
                if ((double)x < 0.0 && RoundToInteger((double)y) != (double)y) {
                    error.result = -F32_MAX;
                }
            } else {
                error.result = g_mathInfinity;
                y *= 0.5;
                if ((double)x < 0.0 && RoundToInteger((double)y) != (double)y) {
                    error.result = -g_mathInfinity;
                }
            }
            if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY || !HandleMathError(&error)) {
                *GetErrorNumberAddress() = MATH_ERRNO_RANGE;
            }
        }
        return FinishMathError(&error);
    }
    if (value == 0.0f && IsFinite(x) && IsFinite(y)) {
        StartError(&error, MATH_ERROR_UNDERFLOW, x, y);
        error.result = 0.0;
        if (g_mathErrorMode == MATH_ERROR_MODE_ERRNO_ONLY || !HandleMathError(&error)) {
            *GetErrorNumberAddress() = MATH_ERRNO_RANGE;
        }
        return FinishMathError(&error);
    }
    return value;
}
