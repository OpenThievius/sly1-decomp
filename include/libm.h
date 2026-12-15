/* SPDX-License-Identifier: CC0-1.0 */
/* What the math library's files (src/libm/) share: the record a checked function hands to the
 * error hook, the error mode and the double infinity it reads, and the runtime's software double
 * routines it calls. Written for this project from the game's code. */
#ifndef LIBM_H
#define LIBM_H

#include "common.h"
#include "runtime_float.h"

/* The record of a domain or range error, given to HandleMathError: its kind (1 domain, 2 a
 * singularity, 3 an overflow, 4 an underflow), the function's name, both arguments, the result
 * to return, and an error code to store when it is not zero. */
typedef struct MathError {
    s32 kind;
    const char* function;
    double firstArg;
    double secondArg;
    double result;
    s32 errorCode;
} MathError;

/* MathError kinds. */
#define MATH_ERROR_DOMAIN 1      /* an argument outside the function's domain */
#define MATH_ERROR_SINGULARITY 2 /* a pole, such as the logarithm of zero */
#define MATH_ERROR_OVERFLOW 3
#define MATH_ERROR_UNDERFLOW 4

/* The error numbers a checked function stores (the C standard's EDOM and ERANGE). */
#define MATH_ERRNO_DOMAIN 0x21
#define MATH_ERRNO_RANGE 0x22

/* g_mathErrorMode values the checked functions test. */
#define MATH_ERROR_MODE_OFF (-1)       /* report nothing */
#define MATH_ERROR_MODE_FINITE 0       /* call the hook, with finite results (the largest float, x or 0) where the others give infinity or NaN */
#define MATH_ERROR_MODE_HOOK 1         /* call the hook; set the error number when it declines */
#define MATH_ERROR_MODE_ERRNO_ONLY 2   /* set the error number without calling the hook */

/* The compiler's own absolute value of a float: the old compiler treats this name as its builtin. */
#ifdef __cplusplus
extern "C" float fabsf(float);
#else
float fabsf(float);
#endif

#endif
