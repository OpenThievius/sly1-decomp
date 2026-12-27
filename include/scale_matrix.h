// SPDX-License-Identifier: CC0-1.0
// A 3x3 matrix times a scale. matrix.cpp has the 4x4 one (ScaleMatrix).
#ifndef SCALE_MATRIX_H
#define SCALE_MATRIX_H

#include "common.h"
#include "placed_object.h"
#include "vu0.h"
#include "functions/memory_copy.h"

// The matrix m times a factor, given in x (Vu0::Scalar).
static inline Mat3 ScaleMatrix3x3(const Mat3& m, u128 factor) return out
{
    Mat3 scaled;
    Vu0::Set(scaled.r[0], Vu0::MulX(Vu0::Q(m.r[0]), factor));
    Vu0::Set(scaled.r[1], Vu0::MulX(Vu0::Q(m.r[1]), factor));
    Vu0::Set(scaled.r[2], Vu0::MulX(Vu0::Q(m.r[2]), factor));
    CopyBytes(&out, &scaled, sizeof(Mat3));
}

#endif
