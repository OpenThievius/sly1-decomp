// SPDX-License-Identifier: CC0-1.0
// The product b a of two rotation matrices: each row of b times a (a row vector turns by b, then
// by a). The game's code writes it in several forms that give the same matrix and differ in how
// they read the rows and store the result: whether a's rows are read in place or loaded once,
// whether b's rows are read by index, and whether each row goes through a vector local or straight
// into the matrix.
#ifndef MUL_ROTATION_H
#define MUL_ROTATION_H

#include "common.h"
#include "vu0.h"
#include "placed_object.h"

// The product into out, a's rows read in place, each result row stored to a vector local and then
// to a matrix local that is copied to out.
static inline void MulRotation(Mat3* out, const Mat3& a, const Mat3& b)
{
    Mat3 r;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vu0::Q(x) = Vu0::RotateXyz(a, Vu0::Q(b.r[0]));
    r.r[0] = x;
    Vu0::Q(y) = Vu0::RotateXyz(a, Vu0::Q(b.r[1]));
    r.r[1] = y;
    Vu0::Q(z) = Vu0::RotateXyz(a, Vu0::Q(b.r[2]));
    r.r[2] = z;
    *out = r;
}

// The same with a's rows loaded once, each result row stored to the matrix local and the vector
// local in one chained assignment.
static inline void MulRotationRowsX(Mat3* out, const Mat3& a, const Mat3& b)
{
    const u128* p = (const u128*)&a;
    u128 a0 = p[0];
    u128 a1 = p[1];
    u128 a2 = p[2];
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Mat3 r;
    Vu0::Q(x) = Vu0::Q(r.r[0]) = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[0]));
    Vu0::Q(y) = Vu0::Q(r.r[1]) = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[1]));
    Vu0::Q(z) = Vu0::Q(r.r[2]) = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[2]));
    *out = r;
}

// The same with a's rows loaded once and b's rows read by index.
static inline void MulRotationRowsIndexed(Mat3* out, const Mat3& a, const Mat3& b)
{
    const u128* p = (const u128*)&a;
    u128 a0 = p[0];
    u128 a1 = p[1];
    u128 a2 = p[2];
    const u128* q = (const u128*)&b;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Mat3 r;
    Vu0::Q(x) = Vu0::RotateRows(a0, a1, a2, q[0]);
    r.r[0] = x;
    Vu0::Q(y) = Vu0::RotateRows(a0, a1, a2, q[1]);
    r.r[1] = y;
    Vu0::Q(z) = Vu0::Q(r.r[2]) = Vu0::RotateRows(a0, a1, a2, q[2]);
    *out = r;
}

// The product written straight into out's rows, with no matrix local, a's rows loaded once and b's
// read by index.
static inline void MulRotationRowsIntoIndexed(Mat3* out, const Mat3& a, const Mat3& b)
{
    const u128* p = (const u128*)&a;
    u128 a0 = p[0];
    u128 a1 = p[1];
    u128 a2 = p[2];
    const u128* q = (const u128*)&b;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vu0::Q(out->r[0]) = Vu0::Q(x) = Vu0::RotateRows(a0, a1, a2, q[0]);
    Vu0::Q(out->r[1]) = Vu0::Q(y) = Vu0::RotateRows(a0, a1, a2, q[1]);
    Vu0::Q(out->r[2]) = Vu0::Q(z) = Vu0::RotateRows(a0, a1, a2, q[2]);
}

// A matrix's three rows set from three quadwords, taken as the signed quadword type.
static inline void SetRows(Mat3& m, const s128& x, const s128& y, const s128& z)
{
    Vu0::Q(m.r[0]) = x;
    Vu0::Q(m.r[1]) = y;
    Vu0::Q(m.r[2]) = z;
}

// The product with a's rows loaded once and the three result rows put in a matrix local by
// SetRows, then copied to out.
static inline void MulRotationSetRows(Mat3* out, const Mat3& a, const Mat3& b)
{
    Mat3 r;
    const u128* p = (const u128*)&a;
    u128 a0 = p[0], a1 = p[1], a2 = p[2];
    u128 x = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[0]));
    u128 y = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[1]));
    u128 z = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[2]));
    SetRows(r, x, y, z);
    *out = r;
}

// A matrix's three rows set from three quadwords already in memory.
static inline void SetRowsFrom(Mat3& m, const u128& x, const u128& y, const u128& z)
{
    Vu0::Q(m.r[0]) = x;
    Vu0::Q(m.r[1]) = y;
    Vu0::Q(m.r[2]) = z;
}

// The product into out through the caller's matrix r: a's rows loaded once, and each result row
// stored to r's row inside SetRowsFrom's arguments, from which out is set.
static inline void MulRotationCopiedVia(Mat3* out, Mat3& r, const Mat3& a, const Mat3& b)
{
    const u128* p = (const u128*)&a;
    u128 a0 = p[0], a1 = p[1], a2 = p[2];
    const Vu0::Vec* q = (const Vu0::Vec*)&b;
    u128 x, y, z;
    SetRowsFrom(*out, Vu0::Q(r.r[0]) = Vu0::Q((s128)(x = Vu0::RotateRows(a0, a1, a2, q[0].q))),
                Vu0::Q(r.r[1]) = Vu0::Q((s128)(y = Vu0::RotateRows(a0, a1, a2, q[1].q))),
                Vu0::Q(r.r[2]) = Vu0::Q((s128)(z = Vu0::RotateRows(a0, a1, a2, q[2].q))));
}

// MulRotationCopiedVia with a matrix local of its own.
static inline void MulRotationCopied(Mat3* out, const Mat3& a, const Mat3& b)
{
    Mat3 r;
    const u128* p = (const u128*)&a;
    u128 a0 = p[0], a1 = p[1], a2 = p[2];
    const Vu0::Vec* q = (const Vu0::Vec*)&b;
    u128 x, y, z;
    SetRowsFrom(*out, Vu0::Q(r.r[0]) = Vu0::Q((s128)(x = Vu0::RotateRows(a0, a1, a2, q[0].q))),
                Vu0::Q(r.r[1]) = Vu0::Q((s128)(y = Vu0::RotateRows(a0, a1, a2, q[1].q))),
                Vu0::Q(r.r[2]) = Vu0::Q((s128)(z = Vu0::RotateRows(a0, a1, a2, q[2].q))));
}

// The product with the three result rows computed first and then set into out by SetRowsFrom.
static inline void MulRotationThenCopy(Mat3* out, const Mat3& a, const Mat3& b)
{
    const u128* p = (const u128*)&a;
    u128 a0 = p[0], a1 = p[1], a2 = p[2];
    u128 x = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[0]));
    u128 y = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[1]));
    u128 z = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[2]));
    SetRowsFrom(*out, Vu0::Q((s128)x), Vu0::Q((s128)y), Vu0::Q((s128)z));
}

// MulRotationThenCopy through the caller's matrix r: each result row stored to r's row inside
// SetRowsFrom's arguments, from which out is set.
static inline void MulRotationThenCopyVia(Mat3* out, Mat3& r, const Mat3& a, const Mat3& b)
{
    const u128* p = (const u128*)&a;
    u128 a0 = p[0], a1 = p[1], a2 = p[2];
    u128 x = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[0]));
    u128 y = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[1]));
    u128 z = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[2]));
    SetRowsFrom(*out, Vu0::Q(r.r[0]) = Vu0::Q((s128)x), Vu0::Q(r.r[1]) = Vu0::Q((s128)y),
                Vu0::Q(r.r[2]) = Vu0::Q((s128)z));
}

// The product returned by value, a's rows loaded once and b's read by index, each result row
// stored to the result and to a vector local in one chained assignment.
static inline Mat3 MulRotationValue(const Mat3& a, const Mat3& b) return r
{
    const u128* p = (const u128*)&a;
    u128 row0 = p[0];
    u128 row1 = p[1];
    u128 row2 = p[2];
    const u128* q = (const u128*)&b;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vu0::Q(x) = Vu0::Q(r.r[0]) = Vu0::RotateRows(row0, row1, row2, q[0]);
    Vu0::Q(y) = Vu0::Q(r.r[1]) = Vu0::RotateRows(row0, row1, row2, q[1]);
    Vu0::Q(r.r[2]) = Vu0::Q(z) = Vu0::RotateRows(row0, row1, row2, q[2]);
}

#endif
