/* SPDX-License-Identifier: CC0-1.0 */
/* The math library's errors. A function with a kernel (src/libm/) checks the kernel's arguments and
 * result, and reports an error by the mode: to the hook, which can choose the result, and in the C
 * library's error number. C. */
#ifndef MATH_ERROR_H
#define MATH_ERROR_H

#include "common.h"
#include "functions/errno.h"

/* MathError.kind */
#define MATH_ERROR_DOMAIN 1      /* an argument the function is not defined for */
#define MATH_ERROR_SINGULARITY 2 /* a pole, such as the logarithm of zero */
#define MATH_ERROR_OVERFLOW 3
#define MATH_ERROR_UNDERFLOW 4

/* An error, for the hook (HandleMathError). */
typedef struct MathError {
    s32 kind;
    const char* function;   /* its name in the C library */
    double firstArg;
    double secondArg;       /* the first again for a function of one */
    double result;          /* what the function returns */
    s32 errorCode;          /* 0, or a number for the hook to set */
} MathError;

/* The error numbers (EDOM and ERANGE). */
#define MATH_ERRNO_DOMAIN 0x21
#define MATH_ERRNO_RANGE 0x22

/* g_mathErrorMode */
#define MATH_ERROR_MODE_OFF (-1)       /* errors are not reported */
#define MATH_ERROR_MODE_FINITE 0       /* as MATH_ERROR_MODE_HOOK, with finite results for infinity and NaN */
#define MATH_ERROR_MODE_HOOK 1         /* the hook is called, and the error number set if it declines */
#define MATH_ERROR_MODE_ERRNO_ONLY 2   /* the error number is set */

/* Sets the error number the hook chose, if any. Returns the function's result. */
static __inline__ f32 FinishMathError(MathError* error)
{
    if (error->errorCode != 0) {
        *GetErrorNumberAddress() = error->errorCode;
    }
    return (f32)error->result;
}

#endif
