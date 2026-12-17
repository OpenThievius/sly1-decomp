// SPDX-License-Identifier: CC0-1.0
// A vector scaled through the script machine's quadword helpers (script_builtins.cpp).
#ifndef SCALED_QUADWORD_H
#define SCALED_QUADWORD_H

#include "common.h"
#include "shapes.h"
#include "functions/script_builtins.h"

typedef int Quadword __attribute__((mode(TI)));

// scale times the vector at source, into dst (the quadword helpers' product).
inline void StoreScaledQuadword(void* dst, f32 scale, void* source)
{
    Quadword scaleQuad;
    StoreFloatAsQuadword((u128*)&scaleQuad, scale);
    Quadword scaleArg = scaleQuad;
    Quadword vector;
    CopyQuadword((u128*)&vector, source);
    StoreQuadword((u128*)dst, ScaleQuadword(scaleArg, vector));
}

#endif
