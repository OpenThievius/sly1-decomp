// SPDX-License-Identifier: CC0-1.0
// The function FindLocalMinimum searches: its value at x, with the caller's context.
#ifndef MINIMUM_FN_H
#define MINIMUM_FN_H

#include "common.h"

typedef f32 (*MinimumFn)(void* ctx, f32 x);

#endif
