// SPDX-License-Identifier: CC0-1.0
// The slope of a surface that waves run over.
#ifndef WAVE_NORMAL_H
#define WAVE_NORMAL_H

#include "common.h"
#include "collider.h"
#include "constant_vectors.h"
#include "oscillator.h"
#include "vu0.h"
#include "functions/oscillator.h"
#include "functions/vector_math.h"

// Turns the normal of a surface at a point the way its waves slope there. The surface's model must have oscillatedParts.
static inline void TurnNormalByWaves(Vec4* normal, Collider* surface, Vec4* point)
{
    Vec4 axes[3];
    Vec4* along = axes;     // the first two: directions along the surface
    axes[2] = *normal;
    BuildPerpendicularPair(&axes[2], along, &g_unitXVector, &g_unitZVector);
    ComputeOscillatorDisplacement(surface->model.oscillatedParts->oscillator, MIN_WAVELENGTH_FELT, point, along, NULL, along,
                                  NULL);
    Vu0::Set(*normal, Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(along[0]), Vu0::Q(along[1])), Vu0::Q(g_unitZVector)));
}

#endif
