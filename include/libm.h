/* SPDX-License-Identifier: CC0-1.0 */
/* The absolute value of a float as a single instruction. The math library itself is in src/libm/. C and
 * C++. */
#ifndef LIBM_H
#define LIBM_H

#ifdef __cplusplus
extern "C" float fabsf(float);
#else
float fabsf(float);
#endif

#endif
