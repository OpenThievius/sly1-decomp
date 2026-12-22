/* SPDX-License-Identifier: CC0-1.0 */
/* Double arithmetic in software, as the processor has none (src/sdk/soft_float.c and
 * soft_float_single.c). The operators of double call these too. C and C++. */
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
s32 CompareDoubles(double a, double b);      /* negative, 0 or positive, as a is to b; 1 with a NaN */
double ConvertS32ToDouble(s32 a);
s32 ConvertDoubleToS32(double a);            /* the conversions to integers drop the fraction and saturate; */
u32 ConvertDoubleToU32(double a);            /* a NaN gives 0 */
double ConvertFloatToDouble(f32 x);
f32 ConvertDoubleToFloat(double x);
u32 ConvertFloatToU32(f32 value);
#ifdef __cplusplus
}
#endif

#endif
