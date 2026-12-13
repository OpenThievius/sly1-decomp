// SPDX-License-Identifier: CC0-1.0
// The function FindLocalMinimum (src/game/math_helpers.cpp) searches: its value at x, with the
// caller's context. Written for this project from what the game's code does.
#ifndef MINIMUM_FN_H
#define MINIMUM_FN_H

#include "common.h"

typedef f32 (*MinimumFn)(void* ctx, f32 x);

#endif
