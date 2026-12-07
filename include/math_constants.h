// SPDX-License-Identifier: CC0-1.0
// The math constants the game's code uses, as the single-precision values its compiler folds them to.
#ifndef MATH_CONSTANTS_H
#define MATH_CONSTANTS_H

#define PI 3.14159274f
#define TWO_PI 6.28318548f
#define HALF_PI 1.57079637f
#define INV_PI 0.318309873f                 // 1 / pi
#define DEGREES_PER_RADIAN 57.2957764f      // 180 / pi
#define RADIANS_PER_DEGREE 0.0174532942f    // pi / 180
#define HALF_RADIANS_PER_DEGREE 0.00872664712f  // pi / 360: halves an angle in degrees and turns it into radians

// The largest float (FLT_MAX): a distance beyond any, an empty box's min corner.
#define F32_MAX 3.40282347e+38f
// A time that never comes: a deadline never reached, an active time that never ends.
#define TIME_NEVER F32_MAX

#endif
