/* SPDX-License-Identifier: CC0-1.0 */
/* The compiler runtime's software floating point routines (src/sdk/soft_float.c and
 * soft_float_single.c), as their callers use them: doubles and floats by value. The routines
 * themselves take and return a double's bits (include/functions/soft_float.h). C and C++ both
 * include this header. Written for this project from the game's code. */
#ifndef RUNTIME_FLOAT_H
#define RUNTIME_FLOAT_H

#include "common.h"

#ifdef __cplusplus
extern "C" {
#endif
double AddDoubles(double a, double b);
double SubtractDoubles(double a, double b);
double MultiplyDoubles(double a, double b);
double DivideDoubles(double a, double b);
s32 CompareDoubles(double a, double b);
double ConvertS32ToDouble(s32 a);
s32 ConvertDoubleToS32(double a);
u32 ConvertDoubleToU32(double a);
double ConvertFloatToDouble(f32 x);
f32 ConvertDoubleToFloat(double x);
u32 ConvertFloatToU32(f32 value);
#ifdef __cplusplus
}
#endif

#endif
