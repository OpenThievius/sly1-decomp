// SPDX-License-Identifier: CC0-1.0
// Matrices: rotations from angles, axes and directions and back, transforms and their inverses, projections.
//
// A matrix is stored by rows and a vector is a row multiplied on the left, v' = v M: x times row 0 plus y
// times row 1 plus z times row 2 (Vu0::Rotate). So the rows of an object's rotation are its x, y and z
// axes in its parent's frame, and a 4x4 transform holds the position in row 3. In a product X Y a vector
// goes through X first, then through Y. A positive angle about an axis turns counterclockwise seen from
// its tip: a quarter turn about z takes x to y. Angles are in radians; headings are measured from x toward
// y about z, elevations up from the xy plane. A camera looks along its x row, its z row up.
#include "common.h"
#include "fpu.h"
#include "shapes.h"
#include "vu0.h"
#include "placed_object.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/arccosine.h"
#include "functions/arcsine.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "math_constants.h"
#include "mul_rotation.h"
#include "libm.h"

// The elements of a Mat3 by row and column.
struct __attribute__((aligned(16))) Matrix3x4 {
    f32 f[3][4];
};

// The fourth row of a transform without a position.
extern const Vec4 g_unitWVector = { 0.0f, 0.0f, 0.0f, 1.0f };

// Clears the position of a transform, and sets its last column to that of any transform.
void ClearMatrixTranslation(Mat4A* self)
{
    self->m[0][3] = 0.0f;
    self->m[1][3] = 0.0f;
    self->m[2][3] = 0.0f;
    *(Vec4*)self->m[3] = g_unitWVector;
}

// Copies the rotation of a transform, without its position. Returns destination.
void* CopyRotationMatrix(Mat4A* destination, const Mat4A* source)
{
    Vu0::Q(destination->m[0]) = Vu0::Q(source->m[0]);
    Vu0::Q(destination->m[1]) = Vu0::Q(source->m[1]);
    Vu0::Q(destination->m[2]) = Vu0::Q(source->m[2]);
    ClearMatrixTranslation(destination);
    return destination;
}

// The rotation in the axes of frame, both given in the same parent's: rotation frame^T.
Mat3 ComputeRotationInFrame(const Mat3& frame, const Mat3& rotation) return out
{
    Vu0::Q(out.r[0]) = Vu0::RotateTransposed(frame, Vu0::Q(rotation.r[0]));
    Vu0::Q(out.r[1]) = Vu0::RotateTransposed(frame, Vu0::Q(rotation.r[1]));
    Vu0::Q(out.r[2]) = Vu0::RotateTransposed(frame, Vu0::Q(rotation.r[2]));
}

// Makes a matrix the identity.
void InitIdentityMatrix(Mat4A* self)
{
    FillMemory(self, 0, sizeof(*self));
    self->m[3][3] = 1.0f;
    self->m[2][2] = 1.0f;
    self->m[1][1] = 1.0f;
    self->m[0][0] = 1.0f;
}

// Multiplies every element of a matrix by scale's x. Returns out.
Mat4A* ScaleMatrix(Mat4A* out, const Mat4A* in, u128 scale)
{
    Vu0::Q(out->m[0]) = Vu0::MulX(Vu0::Q(in->m[0]), scale);
    Vu0::Q(out->m[1]) = Vu0::MulX(Vu0::Q(in->m[1]), scale);
    Vu0::Q(out->m[2]) = Vu0::MulX(Vu0::Q(in->m[2]), scale);
    Vu0::Q(out->m[3]) = Vu0::MulX(Vu0::Q(in->m[3]), scale);
    return out;
}

// The product of two 4x4 matrices. Mind the order: a vector goes through the second parameter first.
Mat4A MultiplyMatrices(const Mat4A& second, const Mat4A& first) return out
{
    u128 m0 = Vu0::Q(second.m[0]);
    u128 m1 = Vu0::Q(second.m[1]);
    u128 m2 = Vu0::Q(second.m[2]);
    u128 m3 = Vu0::Q(second.m[3]);
    Mat4A r;
    Vu0::Q(r.m[0]) = Vu0::Transform4(m0, m1, m2, m3, Vu0::Q(first.m[0]));
    Vu0::Q(out.m[0]) = Vu0::Q(r.m[0]);
    Vu0::Q(r.m[1]) = Vu0::Transform4(m0, m1, m2, m3, Vu0::Q(first.m[1]));
    Vu0::Q(out.m[1]) = Vu0::Q(r.m[1]);
    Vu0::Q(r.m[2]) = Vu0::Transform4(m0, m1, m2, m3, Vu0::Q(first.m[2]));
    Vu0::Q(out.m[2]) = Vu0::Q(r.m[2]);
    Vu0::Q(r.m[3]) = Vu0::Transform4(m0, m1, m2, m3, Vu0::Q(first.m[3]));
    Vu0::Q(out.m[3]) = Vu0::Q(r.m[3]);
}

// Takes v through a transform, as a point with w 1 or a direction with w 0.
void TransformByMatrixWithW(const Mat4A* m, const Vec4* v, f32 w, Vec4* out)
{
    Vu0::Q(*out) = Vu0::Transform(*m, Vu0::Q(*v), w);
}

// Takes a 4-vector through a matrix.
u128 TransformVector4(const Mat4A* m, u128 v)
{
    return Vu0::Transform4(Vu0::Q(m->m[0]), Vu0::Q(m->m[1]), Vu0::Q(m->m[2]), Vu0::Q(m->m[3]), v);
}

// Writes src's transpose to dst.
void CopyTransposedMatrix(const Mat4A* src, Mat4A* dst)
{
    Vu0::Q(dst->m[0]) = Vu0::Q(src->m[0]);
    Vu0::Q(dst->m[1]) = Vu0::Q(src->m[1]);
    Vu0::Q(dst->m[2]) = Vu0::Q(src->m[2]);
    Vu0::Q(dst->m[3]) = Vu0::Q(src->m[3]);
    for (s32 i = 0; i < 3; i++) {
        for (s32 j = i + 1; j < 4; j++) {
            f32 swapped = dst->m[i][j];
            dst->m[i][j] = dst->m[j][i];
            dst->m[j][i] = swapped;
        }
    }
}

// The sum of two matrices.
void AddMatrices(const Mat4A* a, const Mat4A* b, Mat4A* out)
{
    const f32* x = &a->m[0][0];
    const f32* y = &b->m[0][0];
    f32* sum = &out->m[0][0];
    for (s32 i = 0; i < 16; i++) {
        *sum++ = *x++ + *y++;
    }
}

// Builds the rotation by an angle about a unit axis, by Rodrigues' formula (ConvertMatrixToAxisAngle goes back). The
// rows' w stay as they are.
void BuildAxisAngleMatrix(const Vec4* unitAxis, f32 angle, Mat3* out)
{
    const f32* axis = &unitAxis->x;
    f32 (*m)[4] = (f32 (*)[4])out;
    f32 s;
    f32 c;
    s32 i;
    s32 j;

    ComputeSinCos(angle, &s, &c);
    // (1 - cos) times the axis's outer product, plus cos on the diagonal, plus sin times its
    // cross-product matrix
    f32 t = 1.0f - c;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            m[i][j] = t * axis[i] * axis[j];
        }
    }
    for (i = 0; i < 3; i++) {
        m[i][i] += c;
    }
    t = s * axis[2];
    m[0][1] += t;
    m[1][0] -= t;
    t = s * axis[1];
    m[0][2] -= t;
    m[2][0] += t;
    t = s * axis[0];
    m[1][2] += t;
    m[2][1] -= t;
}

// Builds the rotation about a vector's direction by its length.
void BuildRotationFromVector(Vec4* v, Mat3* out)
{
    u128 rotationVector = Vu0::Q(*v);
    f32 angle = Vu0::ToFloat(Vu0::Length(rotationVector));
    if (angle > 0.0001f) {
        Vec4 axis;
        Vec4 inverseLength;
        Vu0::Q(inverseLength) = Vu0::FromFloat(1.0f / angle);
        Vu0::Q(axis) = Vu0::MulX(rotationVector, Vu0::Q(inverseLength));
        BuildAxisAngleMatrix(&axis, angle, out);
    } else {
        *out = g_identityMatrix;
    }
}

// Builds the rotation about x by angles->x, then about y, then about z, all three the parent's axes
// (ConvertMatrixToEulerAngles goes back). The rows' w stay as they are.
void BuildEulerRotationMatrix(const Vec4* angles, Mat3* out)
{
    f32 sinCos[6];
    ComputeSinCos(angles->x, &sinCos[0], &sinCos[1]);
    ComputeSinCos(angles->y, &sinCos[2], &sinCos[3]);
    ComputeSinCos(angles->z, &sinCos[4], &sinCos[5]);
    f32 sinX = sinCos[0];
    f32 cosX = sinCos[1];
    f32 sinY = sinCos[2];
    f32 cosY = sinCos[3];
    f32 cosZ = sinCos[5];
    f32 sinZ = sinCos[4];
    f32 sinXSinY = sinX * sinY;
    f32 cosXSinY = cosX * sinY;
    out->r[0].x = cosY * cosZ;
    out->r[0].y = cosY * sinZ;
    out->r[0].z = -sinY;
    out->r[1].x = sinXSinY * cosZ - cosX * sinZ;
    out->r[1].y = sinXSinY * sinZ + cosX * cosZ;
    out->r[1].z = sinX * cosY;
    out->r[2].x = cosXSinY * cosZ + sinX * sinZ;
    out->r[2].y = cosXSinY * sinZ - sinX * cosZ;
    out->r[2].z = cosX * cosY;
}

// Builds a transform from a position and a rotation.
void BuildMatrixFromRotationAndTranslation(const Vec4* pos, const Mat3* rot, Mat4A* out)
{
    Vu0::Q(out->m[0]) = Vu0::Q(rot->r[0]);
    Vu0::Q(out->m[1]) = Vu0::Q(rot->r[1]);
    Vu0::Q(out->m[2]) = Vu0::Q(rot->r[2]);
    Vu0::Q(out->m[3]) = Vu0::Q(*pos);
    out->m[0][3] = 0.0f;
    out->m[1][3] = 0.0f;
    out->m[2][3] = 0.0f;
    out->m[3][3] = 1.0f;
}

// Builds the inverse of the transform of a position and a rotation.
void InvertRigidTransform(const Vec4* position, const Mat3* rotation, Mat4A* out)
{
    *(Vu0::Rows*)out = Vu0::Transpose(*(const Vu0::Rows*)rotation);
    Vu0::Q(out->m[3]) = Vu0::RotateTransposed(*rotation, Vu0::Q(*position));
    Vu0::Q(out->m[3]) = Vu0::MulX(Vu0::Q(out->m[3]), Vu0::Scalar(-1.0f));
    out->m[0][3] = 0.0f;
    out->m[1][3] = 0.0f;
    out->m[2][3] = 0.0f;
    out->m[3][3] = 1.0f;
}

// Builds a transform that scales along the object's own axes, then turns, then moves.
void BuildScaledTransformMatrix(const Vec4* pos, const Mat3* rot, const Vec4* scale, Mat4A* out)
{
    s32 i;
    s32 j;
    f32* position = out->m[3];
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            out->m[i][j] = (&rot->r[i].x)[j] * (&scale->x)[i];
        }
    }
    for (i = 0; i < 3; i++) {
        position[i] = (&pos->x)[i];
    }
    for (i = 2; i >= 0; i--) {
        out->m[i][3] = 0.0f;
    }
    out->m[3][3] = 1.0f;
}

// The cosine of a rotation's angle, from the matrix's trace.
f32 GetMatrixRotationCosine(const Mat3* m)
{
    return ClampToMagnitude((m->r[0].x + m->r[1].y + m->r[2].z - 1.0f) * 0.5f, 1.0f);
}

// The angle, 0 to pi, and the unit axis of a rotation (BuildAxisAngleMatrix goes back); no turn is about x.
void ConvertMatrixToAxisAngle(Mat3* m, f32* angle, Vec4* axis)
{
    f32 (*e)[4] = (f32 (*)[4])m;
    f32* v = &axis->x;
    f32 c = (e[0][0] + e[1][1] + e[2][2] - 1.0f) * 0.5f;
    if (c > 0.999999f) {
        *angle = 0.0f;
        Vu0::Q(*axis) = Vu0::FromFloats(1.0f, *angle, *angle);
        return;
    }
    // Each squared component of the axis is (diagonal - cos) / (1 - cos), kept so that they add up to 1
    f32 remaining = 1.0f;
    f32 oneMinusCos = remaining - c;
    for (s32 i = 0; i < 2; i++) {
        f32 ratio = (e[i][i] - c) / oneMinusCos;
        f32 squared = fabsf(ratio);
        if (remaining < squared) {
            squared = remaining;
        } else if (squared < 0.0f) {
            squared = 0.0f;
        }
        v[i] = Fpu::Sqrt(squared);
        remaining -= squared;
    }
    v[2] = Fpu::Sqrt(remaining);
    // Their signs. At a half turn the largest is taken as positive, and its row gives the others'
    if (c < -0.9999f) {
        *angle = PI;
        f32 x = v[0];
        f32 y = v[1];
        f32 z = v[2];
        if (x > y) {
            if (x > z) {
                if (e[0][1] < 0.0f) {
                    v[1] = -y;
                }
                if (e[0][2] < 0.0f) {
                    v[2] = -v[2];
                }
            } else {
                if (e[2][0] < 0.0f) {
                    v[0] = -x;
                }
                if (e[2][1] < 0.0f) {
                    v[1] = -v[1];
                }
            }
        } else if (y > z) {
            if (e[1][0] < 0.0f) {
                v[0] = -x;
            }
            if (e[1][2] < 0.0f) {
                v[2] = -v[2];
            }
        } else {
            if (e[2][0] < 0.0f) {
                v[0] = -x;
            }
            if (e[2][1] < 0.0f) {
                v[1] = -v[1];
            }
        }
    } else {
        *angle = Arccosine(c);
        if (e[1][0] > e[0][1]) {
            v[2] = -v[2];
        }
        if (e[2][0] < e[0][2]) {
            v[1] = -v[1];
        }
        if (e[2][1] > e[1][2]) {
            v[0] = -v[0];
        }
    }
}

// The Euler angles of a rotation (BuildEulerRotationMatrix goes back). Close to a quarter turn about y only
// the sum or the difference of the other two is known: x is then 0.
// Bug: at a quarter turn down, z is half a turn off.
void ConvertMatrixToEulerAngles(const Mat3* self, Vec4* out)
{
    f32 nearQuarterTurn = 1.5706964f; // 1e-4 less than pi/2
    f32 pitch = Arcsine(-self->r[0].z);
    out->y = pitch;
    if (pitch < nearQuarterTurn) {
        if (-nearQuarterTurn < pitch) {
            out->x = ArctangentOfRatio(self->r[1].z, self->r[2].z);
            out->z = ArctangentOfRatio(self->r[0].y, self->r[0].x);
        } else {
            out->x = 0.0f;
            out->z = -ArctangentOfRatio(-self->r[1].x, self->r[2].x);
        }
    } else {
        out->x = 0.0f;
        out->z = ArctangentOfRatio(-self->r[1].x, self->r[2].x);
    }
}

// Makes a rotation's rows unit length and perpendicular again; the first keeps its direction.
void OrthonormalizeMatrix(Mat3* m)
{
    Vu0::Q(m->r[0]) = Vu0::DivX(Vu0::Q(m->r[0]), Vu0::Length(Vu0::Q(m->r[0])));
    Vu0::Q(m->r[2]) = Vu0::Cross(Vu0::Q(m->r[0]), Vu0::Q(m->r[1]));
    Vu0::Q(m->r[2]) = Vu0::DivX(Vu0::Q(m->r[2]), Vu0::Length(Vu0::Q(m->r[2])));
    Vu0::Q(m->r[1]) = Vu0::Cross(Vu0::Q(m->r[2]), Vu0::Q(m->r[0]));
    Vu0::Q(m->r[1]) = Vu0::DivX(Vu0::Q(m->r[1]), Vu0::Length(Vu0::Q(m->r[1])));
}

// The turn, in the parent's axes, that takes the rotation `from` to the rotation `to`: from^T to.
void ComputeTurnBetweenRotations(Mat3* from, const Mat3* to, Mat3* out)
{
    Mat3 product;
    Vu0::MulTransposed(product, *from, *to);
    *out = product;
}

// frame^-1 matrix: the transform that carries a point fixed in frame to the same place in matrix's frame.
void MultiplyInverseFrameByMatrix(const Mat4A* frame, const Mat4A* matrix, Mat4A* out)
{
    Mat4A inverse;

    InvertRigidTransform((const Vec4*)frame->m[3], (const Mat3*)frame, &inverse);
    *out = MultiplyMatrices(*matrix, inverse);
}

// The heading of a vector and its elevation above the xy plane (ComputeDirectionFromAngles goes back).
void ConvertVectorToAngles(const Vec4* v, f32* heading, f32* elevation)
{
    *heading = ArctangentOfRatio(v->y, v->x);
    *elevation = ArctangentOfRatio(v->z, Fpu::Sqrt(v->x * v->x + v->y * v->y));
}

// Builds the frame whose x row points at a heading and an elevation, its y row level.
void BuildYawPitchMatrix(f32 yaw, f32 pitch, Mat3* out)
{
    Mat3 yawTurn;
    Mat3 pitchTurn;
    BuildAxisAngleMatrix(&g_unitZVector, yaw, &yawTurn);
    BuildAxisAngleMatrix(&g_unitYVector, -pitch, &pitchTurn);
    *out = MulRotation(yawTurn, pitchTurn);
}

// Builds the frame whose x row is the direction x and whose z row points as far up as that allows.
void BuildBasisFromX(Vec4* x, Mat3* out)
{
    BuildBasisFromXAndZHint(x, &g_unitZVector, out);
}

// Turns a frame by the least that stands its z row up. Writes that turn and the frame after it, each optional.
void RotateMatrixUpright(Mat3* self, Mat3* outTurn, Mat3* out)
{
    Mat3 rotation;
    Mat3 rotated;
    Mat3 product;
    Mat3* upright = outTurn ? outTurn : &rotation;
    BuildShortestArcRotation(&self->r[2], &g_unitZVector, upright);
    if (out) {
        u128 row0 = Vu0::Rotate(*upright, Vu0::Q(self->r[0]));
        u128 row1 = Vu0::RotateXyz(*upright, Vu0::Q(self->r[1]));
        u128 row2 = Vu0::Rotate(*upright, Vu0::Q(self->r[2]));
        Vu0::Q(product.r[0]) = row0;
        Vu0::Q(rotated.r[0]) = row0;
        Vu0::Q(product.r[1]) = row1;
        Vu0::Q(rotated.r[1]) = row1;
        Vu0::Q(product.r[2]) = row2;
        Vu0::Q(rotated.r[2]) = row2;
        Vu0::Q(out->r[0]) = row0;
        Vu0::Q(out->r[1]) = row1;
        Vu0::Q(out->r[2]) = row2;
    }
}

// Inverts an n by n matrix by Gauss-Jordan elimination on its columns, with pivoting. Returns 0, with inverse
// undefined, when it is singular.
s32 InvertSquareMatrix(s32 n, f32* matrix, f32* inverse)
{
    s32 ok = 0;
    PushBackMemoryMark();
    s32 size = n * n * sizeof(f32);
    f32* m = (f32*)AllocateBackMemory(size);
    CopyMemory(m, matrix, size);
    s32 i;
    s32 j;
    s32 k;
    f32 value;
    for (i = 0; i < n; i++) {
        for (j = 0; j < n; j++) {
            inverse[i * n + j] = i == j ? 1.0f : 0.0f;
        }
    }
    // Forward elimination: pick the largest pivot of each row, swap columns, clear the entries
    // right of the diagonal
    for (i = 0; i < n; i++) {
        s32 pivot = i;
        s32 row = i * n;
        f32 pivotSize = fabsf(m[row + i]);
        for (k = i + 1; k < n; k++) {
            value = fabsf(m[row + k]);
            if (pivotSize < value) {
                pivot = k;
                pivotSize = value;
            }
        }
        if (pivotSize == 0.0f) {
            goto done;
        }
        if (pivot != i) {
            for (k = 0; k < n; k++) {
                f32 swapM = m[k * n + i];
                m[k * n + i] = m[k * n + pivot];
                m[k * n + pivot] = swapM;
                f32 swapB = inverse[k * n + i];
                inverse[k * n + i] = inverse[k * n + pivot];
                inverse[k * n + pivot] = swapB;
            }
        }
        for (j = i + 1; j < n; j++) {
            value = m[i * n + j] / m[i * n + i];
            for (k = 0; k < n; k++) {
                m[k * n + j] -= value * m[k * n + i];
                inverse[k * n + j] -= value * inverse[k * n + i];
            }
        }
    }
    // Backward elimination: clear the entries left of the diagonal
    for (i = n - 1; i >= 0; i--) {
        for (j = 0; j < i; j++) {
            value = m[i * n + j] / m[i * n + i];
            for (k = 0; k < n; k++) {
                m[k * n + j] -= value * m[k * n + i];
                inverse[k * n + j] -= value * inverse[k * n + i];
            }
        }
    }
    // Divide by the diagonal that is left
    for (i = 0; i < n; i++) {
        value = m[i * n + i];
        for (j = 0; j < n; j++) {
            inverse[j * n + i] /= value;
        }
    }
    ok = 1;
done:
    PopBackMemoryMark();
    return ok;
}

// InvertSquareMatrix for a 3x3 matrix.
s32 InvertMatrix3x3(Matrix3x4* in, Matrix3x4* out)
{
    s32 ok = 0;
    Matrix3x4 m = *in;
    s32 i;
    s32 j;
    s32 k;
    f32 value;
    *(Mat3*)out = g_identityMatrix;
    // Forward elimination: pick the largest pivot of each row, swap columns, clear the entries
    // right of the diagonal
    for (i = 0; i < 3; i++) {
        j = i;
        f32 best = fabsf(m.f[i][j]);
        for (k = i + 1; k < 3; k++) {
            value = fabsf(m.f[i][k]);
            if (best < value) {
                best = value;
                j = k;
            }
        }
        if (best == 0.0f) {
            goto done;
        }
        if (j != i) {
            for (k = 0; k < 3; k++) {
                f32 pivotM = m.f[k][j];
                f32 pivotOut = out->f[k][j];
                f32 diagonalM = m.f[k][i];
                f32 diagonalOut = out->f[k][i];
                m.f[k][i] = pivotM;
                out->f[k][i] = pivotOut;
                m.f[k][j] = diagonalM;
                out->f[k][j] = diagonalOut;
            }
        }
        for (j = i + 1; j < 3; j++) {
            value = m.f[i][j] / m.f[i][i];
            for (k = 0; k < 3; k++) {
                m.f[k][j] -= value * m.f[k][i];
                out->f[k][j] -= value * out->f[k][i];
            }
        }
    }
    // Backward elimination: clear the entries left of the diagonal
    for (i = 2; i >= 0; i--) {
        for (j = 0; j < i; j++) {
            value = m.f[i][j] / m.f[i][i];
            for (k = 0; k < 3; k++) {
                m.f[k][j] -= value * m.f[k][i];
                out->f[k][j] -= value * out->f[k][i];
            }
        }
    }
    // Divide by the diagonal that is left
    for (i = 0; i < 3; i++) {
        value = m.f[i][i];
        for (j = 0; j < 3; j++) {
            out->f[j][i] /= value;
        }
    }
    ok = 1;
done:
    return ok;
}

// InvertSquareMatrix for a 4x4 matrix.
s32 InvertMatrix4x4(void* matrix, void* inverse)
{
    return InvertSquareMatrix(4, (f32*)matrix, (f32*)inverse);
}

// Builds the frame whose x row is the direction x and whose y row is as near the hint as that allows.
void BuildBasisFromXAndYHint(Vec4* x, Vec4* hint, Mat3* out)
{
    Vec4 perpendicular;
    out->r[0] = *x;
    Vu0::Q(out->r[0]) = Vu0::NormalizeOr(Vu0::Q(out->r[0]), Vu0::Q(g_unitXVector));
    u128 cross = Vu0::Cross(Vu0::Q(out->r[0]), Vu0::Q(*hint));
    Vu0::Q(out->r[2]) = cross;
    Vu0::Q(perpendicular) = cross;
    u128 length = Vu0::Length(cross);
    Vu0::Q(out->r[2]) = Vu0::DivX(cross, length);
    if (Vu0::ToFloat(length) < 0.0001f) {
        ComputeUnitPerpendicular(&out->r[0], &out->r[2]);
    }
    Vu0::Q(out->r[1]) = Vu0::Cross(Vu0::Q(out->r[2]), Vu0::Q(out->r[0]));
}

// Builds the frame whose x row is the direction x and whose z row is as near the hint as that allows.
void BuildBasisFromXAndZHint(const Vec4* x, const Vec4* hint, Mat3* out)
{
    Vec4 perpendicular;
    out->r[0] = *x;
    Vu0::Q(out->r[0]) = Vu0::NormalizeOr(Vu0::Q(out->r[0]), Vu0::Q(g_unitXVector));
    u128 cross = Vu0::Cross(Vu0::Q(*hint), Vu0::Q(out->r[0]));
    Vu0::Q(out->r[1]) = cross;
    Vu0::Q(perpendicular) = cross;
    u128 length = Vu0::Length(cross);
    Vu0::Q(out->r[1]) = Vu0::DivX(cross, length);
    if (Vu0::ToFloat(length) < 0.0001f) {
        ComputeUnitPerpendicular(&out->r[0], &out->r[1]);
    }
    Vu0::Q(out->r[2]) = Vu0::Cross(Vu0::Q(out->r[0]), Vu0::Q(out->r[1]));
}

// Builds the least turn that takes the direction of `from` to that of `to`; a half turn is about any axis
// perpendicular to them. A vector of no length counts as z.
void BuildShortestArcRotation(const Vec4* from, const Vec4* to, Mat3* out)
{
    Vec4 fromUnit = *from;
    Vec4 toUnit = *to;
    Vec4 axis;
    Vu0::Q(fromUnit) = Vu0::NormalizeOr(Vu0::Q(fromUnit), Vu0::Q(g_unitZVector));
    u128 toUnitVec = Vu0::NormalizeOr(Vu0::Q(toUnit), Vu0::Q(g_unitZVector));
    Vu0::Set(toUnit, toUnitVec);
    Vu0::Set(axis, Vu0::Cross(Vu0::Q(fromUnit), toUnitVec));
    f32 sine = Vu0::ToFloat(Vu0::Length(Vu0::Q(axis)));
    if (sine < 0.0001f) {
        Vu0::Set(axis, Vu0::Cross(Vu0::Q(g_unitXVector), Vu0::Q(fromUnit)));
        sine = Vu0::ToFloat(Vu0::Length(Vu0::Q(axis)));
        if (sine < 0.0001f) {
            Vu0::Set(axis, Vu0::Cross(Vu0::Q(g_unitYVector), Vu0::Q(fromUnit)));
            sine = Vu0::ToFloat(Vu0::Length(Vu0::Q(axis)));
        }
    }
    u128 cosine = Vu0::Dot(Vu0::Q(fromUnit), Vu0::Q(toUnit));
    Vu0::Set(axis, Vu0::DivX(Vu0::Vec::Of(axis).q, Vu0::Scalar(sine)));
    f32 angle = Arccosine(Vu0::ToFpuFloat(cosine));
    BuildAxisAngleMatrix(&axis, angle, out);
}

// Builds the perspective projection of a view along z: x and y become scale x / z + offset, and the depth
// goes from 1 at nearValue to -1 at farValue.
void BuildProjectionMatrix(Mat4A* self, f32 scaleX, f32 scaleY, f32 offsetX, f32 offsetY, f32 nearValue, f32 farValue)
{
    FillMemory(self, 0, sizeof(*self));
    f32 depthScale = (nearValue + farValue) / (nearValue - farValue);
    self->m[0][0] = scaleX;
    self->m[2][0] = offsetX;
    self->m[1][1] = scaleY;
    self->m[2][1] = offsetY;
    self->m[2][2] = depthScale;
    self->m[3][2] = nearValue * (1.0f - depthScale);
    self->m[2][3] = 1.0f;
}

// Builds the transform that scales everything about a point.
void BuildUniformScaleAboutPoint(const Vec4* point, Mat4A* out, f32 factor)
{
    Vec4 scale;
    Vu0::Q(scale) = Vu0::Splat(factor);
    BuildScaleAboutFrame(point, NULL, &scale, out);
}

// A matrix of zeros.
static inline void ClearMatrix(Mat4A* m)
{
    FillMemory(m, 0, sizeof(*m));
}

// Builds the transform that scales along the axes of the frame of rot at pos, each null for the world's.
void BuildScaleAboutFrame(const Vec4* pos, const Mat3* rot, const Vec4* scale, Mat4A* out)
{
    Mat4A frame;
    Mat4A inverse;
    Mat4A scaling;
    Mat4A step;

    if (!pos) {
        pos = &g_zeroVector;
    }
    if (!rot) {
        rot = &g_identityMatrix;
    }
    BuildMatrixFromRotationAndTranslation(pos, rot, &frame);
    InvertRigidTransform(pos, rot, &inverse);
    ClearMatrix(&scaling);
    scaling.m[0][0] = scale->x;
    scaling.m[1][1] = scale->y;
    scaling.m[2][2] = scale->z;
    scaling.m[3][3] = 1.0f;
    step = MultiplyMatrices(scaling, inverse);
    *out = MultiplyMatrices(frame, step);
}

// BuildShortestArcRotation without its trigonometry; a half turn is about x, and there is no turn when either
// vector has no length.
void BuildRotationBetweenVectors(Vec4* from, Vec4* to, Mat3* out)
{
    Vec4 axis;
    f32 lengthFrom = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(*from)));
    f32 lengthTo = Vu0::ToFloat(Vu0::Length(Vu0::Q(*to)));
    if (lengthFrom < 0.0001f || lengthTo < 0.0001f) {
        *out = g_identityMatrix;
        return;
    }
    u128 cross = Vu0::Cross(Vu0::Q(*from), Vu0::Q(*to));
    u128 crossLength = Vu0::Length(cross);
    const Vec4* fallback = &g_unitXVector;
    Vu0::Q(axis) = cross;
    if (Vu0::ToFloat(crossLength) < 0.0001f) {
        axis = *fallback;
    } else {
        Vu0::Q(axis) = Vu0::DivX(cross, crossLength);
    }
    // Rodrigues' formula, as in BuildAxisAngleMatrix
    f32 lengths = lengthFrom * lengthTo;
    f32 sine = Vu0::ToFpuFloat(crossLength) / lengths;
    f32 cosine = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(*from), Vu0::Q(*to))) / lengths;
    f32 (*rot)[4] = (f32 (*)[4])out;
    f32 t = 1.0f - cosine;
    s32 i;
    s32 j;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            rot[i][j] = t * ((f32*)&axis)[i] * ((f32*)&axis)[j];
        }
    }
    for (i = 0; i < 3; i++) {
        rot[i][i] += cosine;
    }
    t = sine * axis.z;
    rot[0][1] += t;
    rot[1][0] -= t;
    t = sine * axis.y;
    rot[0][2] -= t;
    rot[2][0] += t;
    t = sine * axis.x;
    rot[1][2] += t;
    rot[2][1] -= t;
}
