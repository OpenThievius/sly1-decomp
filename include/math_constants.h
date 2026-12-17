// SPDX-License-Identifier: CC0-1.0
// The math constants the game's code uses, as the single-precision values its compiler folds them to.
#ifndef MATH_CONSTANTS_H
#define MATH_CONSTANTS_H

#define PI 3.1415927f
#define TWO_PI 6.2831855f
#define HALF_PI 1.5707964f
#define INV_PI 0.31830987f                 // 1 / pi
#define DEGREES_PER_RADIAN 57.295776f      // 180 / pi
#define RADIANS_PER_DEGREE 0.017453294f    // pi / 180
#define HALF_RADIANS_PER_DEGREE 0.008726647f  // pi / 360: halves an angle in degrees and turns it into radians

// An angle in degrees, in radians.
#define DEGREES_TO_RADIANS(degrees) ((degrees) * PI / 180.0f)

// The largest float (FLT_MAX): a distance beyond any, an empty box's min corner.
#define F32_MAX 3.4028235e38f
// A time that never comes: a deadline never reached, an active time that never ends.
#define TIME_NEVER F32_MAX

#endif
