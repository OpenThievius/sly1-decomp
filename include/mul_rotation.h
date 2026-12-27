// SPDX-License-Identifier: CC0-1.0
// Products of two rotation matrices, a vector going through b first, then through a: each row of the product is
// b's row through a. All of them give the same matrix.
#ifndef MUL_ROTATION_H
#define MUL_ROTATION_H

#include "common.h"
#include "vu0.h"
#include "placed_object.h"

// The product as a value.
static inline Mat3 MulRotation(const Mat3& a, const Mat3& b) return product
{
    const u128* rows = (const u128*)&a;
    u128 a0 = rows[0];
    u128 a1 = rows[1];
    u128 a2 = rows[2];
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vu0::Set(x, Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[0])));
    product.r[0] = x;
    Vu0::Set(y, Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[1])));
    product.r[1] = y;
    Vu0::Set(z, Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[2])));
    product.r[2] = z;
}

// The same as MulRotation, but each row is written straight into the product.
static inline Mat3 MulRotationDirect(const Mat3& a, const Mat3& b) return product
{
    const u128* aRows = (const u128*)&a;
    u128 a0 = aRows[0];
    u128 a1 = aRows[1];
    u128 a2 = aRows[2];
    const u128* bRows = (const u128*)&b;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vu0::Q(x) = Vu0::Q(product.r[0]) = Vu0::RotateRows(a0, a1, a2, bRows[0]);
    Vu0::Q(y) = Vu0::Q(product.r[1]) = Vu0::RotateRows(a0, a1, a2, bRows[1]);
    Vu0::Q(product.r[2]) = Vu0::Q(z) = Vu0::RotateRows(a0, a1, a2, bRows[2]);
}

// The same product as MulRotation, which is the one to use where either will do.
static inline Mat3 MulRotationByRow(const Mat3& a, const Mat3& b) return product
{
    const u128* aRows = (const u128*)&a;
    u128 a0 = aRows[0];
    u128 a1 = aRows[1];
    u128 a2 = aRows[2];
    const u128* bRows = (const u128*)&b;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vu0::Set(x, Vu0::RotateRows(a0, a1, a2, bRows[0]));
    product.r[0] = x;
    Vu0::Set(y, Vu0::RotateRows(a0, a1, a2, bRows[1]));
    product.r[1] = y;
    Vu0::Set(z, Vu0::RotateRows(a0, a1, a2, bRows[2]));
    product.r[2] = z;
}

// Sets a matrix's rows.
static inline void SetRows(Mat3& m, const u128& x, const u128& y, const u128& z)
{
    Vu0::Q(m.r[0]) = x;
    Vu0::Q(m.r[1]) = y;
    Vu0::Q(m.r[2]) = z;
}

// Writes the product to out and to product. The whole product is made before out changes, so out may be a or b.
static inline void MulRotationIntoBoth(Mat3* out, Mat3& product, const Mat3& a, const Mat3& b)
{
    const u128* aRows = (const u128*)&a;
    u128 a0 = aRows[0];
    u128 a1 = aRows[1];
    u128 a2 = aRows[2];
    const Vu0::Vec* bRows = (const Vu0::Vec*)&b;
    u128 x;
    u128 y;
    u128 z;
    SetRows(*out, Vu0::Q(product.r[0]) = Vu0::Q((s128)(x = Vu0::RotateRows(a0, a1, a2, bRows[0].q))),
            Vu0::Q(product.r[1]) = Vu0::Q((s128)(y = Vu0::RotateRows(a0, a1, a2, bRows[1].q))),
            Vu0::Q(product.r[2]) = Vu0::Q((s128)(z = Vu0::RotateRows(a0, a1, a2, bRows[2].q))));
}

// Writes the product to out, which may be a or b.
static inline void MulRotationInto(Mat3* out, const Mat3& a, const Mat3& b)
{
    Mat3 product;
    MulRotationIntoBoth(out, product, a, b);
}

// Writes the product to out, all rows at the end.
static inline void MulRotationThenSet(Mat3* out, const Mat3& a, const Mat3& b)
{
    const u128* aRows = (const u128*)&a;
    u128 a0 = aRows[0];
    u128 a1 = aRows[1];
    u128 a2 = aRows[2];
    u128 x = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[0]));
    u128 y = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[1]));
    u128 z = Vu0::RotateRows(a0, a1, a2, Vu0::Q(b.r[2]));
    SetRows(*out, Vu0::Q((s128)x), Vu0::Q((s128)y), Vu0::Q((s128)z));
}

#endif
