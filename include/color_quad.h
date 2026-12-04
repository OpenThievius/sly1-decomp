// SPDX-License-Identifier: CC0-1.0
// An HSV or RGB colour as four floats.
#ifndef COLOR_QUAD_H
#define COLOR_QUAD_H

#include "common.h"

// An HSV or RGB colour as four floats, 0 to 255 per channel as ConvertHsv255ToRgb255 uses it.
struct __attribute__((aligned(16))) ColorQuad { f32 v[4]; };

#endif
