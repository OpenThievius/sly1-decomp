// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "fpu.h"
#include "shapes.h"
#include "vu0.h"
#include "placed_object.h"
#include "globals.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "math_constants.h"

// Matrices and vectors: identity and transposition, rotations from angles and an axis, the
// transforms of placed objects, angles back from a matrix or a vector, inversion, a projection;
// many of them VU0 assembly.
//
// The convention every function here follows. A matrix is stored by rows: Mat3 is three Vec4
// rows, Mat4/Mat4A four. A vector is a row vector multiplied on the left, v' = v M: x times row
// 0 plus y times row 1 plus z times row 2 (Vu0::Rotate, Transform, Transform4). So row i of a
// rotation is where it takes axis i, and the rows of an object's matrix are its x, y and z axes in
// its parent's frame; Vu0::RotateTransposed (v M^T, the dot of v with each row) goes back. A 4x4
// transform holds the rotation in rows 0 to 2 (w 0) and the translation in row 3 (w 1): the point
// (x, y, z, 1) goes to x row0 + y row1 + z row2 + row3. A product X Y of stored matrices (row i of
// it is row i of X times Y) takes a row vector through X first, then through Y; in the column-
// vector reading, where each matrix stands for its transpose, the same product is Y after X. A
// positive angle about a unit axis turns right-handed (counterclockwise looking down the axis):
// a quarter turn about z takes x to y. Angles are in radians. Headings are measured from x toward
// y about z and elevations up from the xy plane toward z (VectorToAngles); a camera looks along
// its x row with its z row up (BuildViewProjectionMatrix).

// A 4x4 matrix as ResetMatrixHomogeneous writes it: the last word of the first three rows, then the
// fourth row as one quadword.
struct HomogeneousMatrix {
    u8 pad0[0xC];  s32 row0W;
    u8 pad1[0xC];  s32 row1W;
    u8 pad2[0xC];  s32 row2W;
    Quad16 row3;
};

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" f32 Arcsine(f32 x);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
extern "C" f32 Arccosine(f32 x);

// The fourth row of a 4x4 matrix: 0 0 0 1.
extern const Quad16 g_unitWQuad = { { 0, 0, 0, 0x3F800000 } };

// Clears the w of the first three rows and sets the fourth row to the unit w quad (0, 0, 0, 1).
void ResetMatrixHomogeneous(HomogeneousMatrix* self)
{
    self->row0W = 0;
    self->row1W = 0;
    self->row2W = 0;
    self->row3 = g_unitWQuad;
}

// Copies the first three rows of a matrix and resets the homogeneous parts; returns the
// destination.
void* CopyRotationMatrix(Quad16* destination, const Quad16* source)
{
    destination[0] = source[0];
    destination[1] = source[1];
    destination[2] = source[2];
    ResetMatrixHomogeneous((HomogeneousMatrix*)destination);
    return destination;
}

// b times a's transpose (b a^T), for 3x3 matrices: row i of out holds the dots of b's row i with
// a's rows, which is b's row i in a's axes. As rotations, b and then the inverse of a.
Mat3 MultiplyByTransposedMatrix3x3(const Mat3& a, const Mat3& b) return out
{
    Vu0::Q(out.r[0]) = Vu0::RotateTransposed(a, Vu0::Q(b.r[0]));
    Vu0::Q(out.r[1]) = Vu0::RotateTransposed(a, Vu0::Q(b.r[1]));
    Vu0::Q(out.r[2]) = Vu0::RotateTransposed(a, Vu0::Q(b.r[2]));
}

// Sets a 4x4 matrix to the identity.
void InitIdentityMatrix(Mat4* self)
{
    FillMemory(self, 0, sizeof(*self));
    self->m[3][3] = 1.0f;
    self->m[2][2] = 1.0f;
    self->m[1][1] = 1.0f;
    self->m[0][0] = 1.0f;
}

// Scales every element of a 4x4 matrix by scale's x into out; returns out.
Mat4A* ScaleMatrix(Mat4A* out, const Mat4A* in, u128 scale)
{
    const Quad16* a = (const Quad16*)in;
    Quad16* r = (Quad16*)out;
    Vu0::Q(r[0]) = Vu0::MulX(Vu0::Q(a[0]), scale);
    Vu0::Q(r[1]) = Vu0::MulX(Vu0::Q(a[1]), scale);
    Vu0::Q(r[2]) = Vu0::MulX(Vu0::Q(a[2]), scale);
    Vu0::Q(r[3]) = Vu0::MulX(Vu0::Q(a[3]), scale);
    return out;
}

// The product first second of two 4x4 matrices, returned by value: row i of the result is row i
// of first through second (Transform4), so a row vector goes through first, then second. Note the
// order: the first parameter is the matrix applied second (MultiplyMatrices(a, b) is b a). Each
// row is stored to the result as soon as it is made.
Mat4A MultiplyMatrices(const Mat4A& second, const Mat4A& first) return out
{
    const Quad16* m = (const Quad16*)&second;
    const Quad16* in = (const Quad16*)&first;
    u128 m0 = Vu0::Q(m[0]);
    u128 m1 = Vu0::Q(m[1]);
    u128 m2 = Vu0::Q(m[2]);
    u128 m3 = Vu0::Q(m[3]);
    Quad16 r[4];
    Vu0::Q(r[0]) = Vu0::Transform4(m0, m1, m2, m3, Vu0::Q(in[0]));
    ((Quad16*)&out)[0] = r[0];
    Vu0::Q(r[1]) = Vu0::Transform4(m0, m1, m2, m3, Vu0::Q(in[1]));
    ((Quad16*)&out)[1] = r[1];
    Vu0::Q(r[2]) = Vu0::Transform4(m0, m1, m2, m3, Vu0::Q(in[2]));
    ((Quad16*)&out)[2] = r[2];
    Vu0::Q(r[3]) = Vu0::Transform4(m0, m1, m2, m3, Vu0::Q(in[3]));
    ((Quad16*)&out)[3] = r[3];
}

LINKER_REMNANT(func_001886F8);

// The point v through m, with w as its fourth coordinate: v.x m[0] + v.y m[1] + v.z m[2] + w m[3]
// (w 1 for a point, 0 for a direction).
void TransformByMatrixWithW(const Quad16* m, const Vec4* v, f32 w, Vec4* out)
{
    Vu0::Q(*out) = Vu0::Transform(*m, Vu0::Q(*v), w);
}

// The 4-vector v through the 4x4 matrix m: v m, all four lanes.
u128 TransformVector4(void* m, u128 v)
{
    const Quad16* r = (const Quad16*)m;
    return Vu0::Transform4(Vu0::Q(r[0]), Vu0::Q(r[1]), Vu0::Q(r[2]), Vu0::Q(r[3]), v);
}

// Copies a 4x4 matrix and transposes the copy.
void CopyTransposedMatrix(Quad16* src, Quad16* dst)
{
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
    dst[3] = src[3];
    f32 (*m)[4] = (f32 (*)[4])dst;
    // Swap each element above the diagonal with its mirror below it
    for (s32 i = 0; i < 3; i++) {
        for (s32 j = i + 1; j < 4; j++) {
            f32 swapped = m[i][j];
            f32* mirror = &((f32*)dst)[j * 4 + i];
            m[i][j] = *mirror;
            *mirror = swapped;
        }
    }
}

// out = a + b, element by element, for 16 floats.
void AddMatrices(f32* a, f32* b, f32* out)
{
    s32 count = 15;
    do {
        *out++ = *a++ + *b++;
    } while (--count >= 0);
}

LINKER_REMNANT(func_00188848);

// Builds the rotation by angle radians about the unit axis v (Rodrigues' formula) into the 3x3
// part of out: right-handed, so a quarter turn about z takes x to y. In the row convention it is
// the transpose of the textbook column-vector matrix: the sine terms change sign across the
// diagonal. MatrixToAxisAngle takes it apart again.
void BuildAxisAngleMatrix(const Vec4* v, f32 angle, Mat3* out)
{
    const f32* axis = &v->x;
    f32 (*m)[4] = (f32 (*)[4])out;
    f32 s;
    f32 c;
    s32 i;
    s32 j;
    f32 t;

    ComputeSinCos(angle, &s, &c);
    // Rodrigues: (1 - cos) times the axis's outer product, plus cos on the diagonal, plus sin times
    // the axis's cross-product matrix
    t = 1.0f - c;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            m[i][j] = t * axis[i] * axis[j];
        }
    }
    for (i = 0; i < 3; i++) {
        m[i][i] += c;
    }
    // The sine terms, of opposite signs on each side of the diagonal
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

struct __attribute__((aligned(16))) Matrix3x4 { f32 f[3][4]; };

// The rotation of a rotation vector: about the vector's direction by its length in radians (the
// inverse of MatrixToAxisAngle with the angle folded into the axis), or the identity when the
// vector is shorter than 0.0001.
void BuildRotationFromVector(Vec4* v, Mat3* mat)
{
    u128 rotationVector = Vu0::Q(*v);
    f32 angle = Vu0::ToFloat(Vu0::Length(rotationVector));
    if (0.0001f < angle) {
        Vec4 axis;
        Vec4 inverseLength;
        Vu0::Q(inverseLength) = Vu0::FromFloat(1.0f / angle);
        Vu0::Q(axis) = Vu0::MulX(rotationVector, Vu0::Q(inverseLength));
        BuildAxisAngleMatrix(&axis, angle, mat);
    } else {
        *mat = g_identityMatrix;
    }
}

// Builds the rotation of three Euler angles in radians into the 3x3 part of out (the w words are
// not written): the product Rx(in[0]) Ry(in[1]) Rz(in[2]) of the BuildAxisAngleMatrix rotations
// about x, y and z, so a row vector turns about x first, then about y, then about z, all three
// about the parent's fixed axes. Its first row is (cos y cos z, cos y sin z, -sin y).
// MatrixToEulerAngles reads the angles back.
void BuildEulerRotationMatrix(f32* in, f32* out)
{
    f32 sc[6];
    ComputeSinCos(in[0], &sc[0], &sc[1]);
    ComputeSinCos(in[1], &sc[2], &sc[3]);
    ComputeSinCos(in[2], &sc[4], &sc[5]);
    f32 sa = sc[0], ca = sc[1], sb = sc[2], cb = sc[3], cg = sc[5], sg = sc[4];
    f32 sasb = sa * sb;
    f32 casb = ca * sb;
    out[0] = cb * cg;
    out[1] = cb * sg;
    out[2] = -sb;
    out[4] = sasb * cg - ca * sg;
    out[5] = sasb * sg + ca * cg;
    out[6] = sa * cb;
    out[8] = casb * cg + sa * sg;
    out[9] = casb * sg - sa * cg;
    out[10] = ca * cb;
}

// Builds a 4x4 transform from a rotation (rows with w 0) and a position (fourth row, w 1).
void BuildMatrixFromRotationAndTranslation(const Vec4* pos, const Mat3* rot, Mat4A* out)
{
    const Quad16* translation = (const Quad16*)pos;
    const Quad16* rows = (const Quad16*)rot;
    Quad16* dst = (Quad16*)out;
    dst[0] = rows[0];
    dst[1] = rows[1];
    dst[2] = rows[2];
    dst[3] = *translation;
    out->m[0][3] = 0.0f;
    out->m[1][3] = 0.0f;
    out->m[2][3] = 0.0f;
    out->m[3][3] = 1.0f;
}

// Inverse of a rigid transform given as a translation and a rotation: the transposed rotation, with
// the translation rotated by it and negated as the fourth row (w 1).
void InvertRigidTransform(void* position, void* rotation, Quad16* out)
{
    *(Vu0::Rows*)out = Vu0::Transpose(*(Vu0::Rows*)rotation);
    Vu0::Q(out[3]) = Vu0::RotateTransposed(*(Vu0::Rows*)rotation, Vu0::Q(*(Quad16*)position));
    Vu0::Q(out[3]) = Vu0::MulX(Vu0::Q(out[3]), Vu0::Scalar(-1.0f));
    out[0].w[3] = 0;
    out[1].w[3] = 0;
    out[2].w[3] = 0;
    *(f32*)&out[3].w[3] = 1.0f;
}

// Builds a transform: each rotation row times its scale component (diag(scale) rot, so the scale
// acts along the object's own axes before the rotation), the position as the fourth row and
// 0, 0, 0, 1 as the last column.
void BuildScaledTransformMatrix(f32* pos, f32 (*rot)[4], f32* scale, f32 (*out)[4])
{
    s32 i;
    s32 j;
    f32* trans = out[3];
    f32* col = &out[0][3];
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++)
            out[i][j] = rot[i][j] * scale[i];
    }
    for (i = 0; i < 3; i++)
        trans[i] = pos[i];
    for (i = 2; i >= 0; i--)
        col[i * 4] = 0.0f;
    out[3][3] = 1.0f;
}

LINKER_REMNANT(func_00188CC8);

// The cosine of the matrix's rotation angle: (trace - 1) / 2, limited to -1..1.
f32 GetMatrixRotationCosine(f32* m)
{
    return ClampToMagnitude((m[0] + m[5] + m[10] - 1.0f) * 0.5f, 1.0f);
}

// Converts a rotation matrix to an angle in radians (*angle, 0 to pi) and a unit axis, the inverse
// of BuildAxisAngleMatrix (a turn by +angle about the axis): the angle from the trace, the axis
// components from the diagonal, signed by the off-diagonal differences (m[0][1] - m[1][0] is
// 2 sin(angle) z, and so on). A cosine over 0.999999 gives angle 0 about x; one under -0.9999 a
// half turn (angle pi), whose largest component is kept positive and gives the others' signs.
void MatrixToAxisAngle(Mat3* m, f32* angle, Vec4* axis)
{
    f32 (*e)[4] = (f32 (*)[4])m;
    f32* v = &axis->x;
    f32 c = (e[0][0] + e[1][1] + e[2][2] - 1.0f) * 0.5f;
    if (0.999999f < c) {
        *angle = 0.0f;
        Vu0::Q(*axis) = Vu0::FromFloats(1.0f, *angle, *angle);
        return;
    }
    // Each squared axis component is |diagonal - cos| / (1 - cos), at most what is left of 1; the
    // last takes the rest
    f32 rem = 1.0f;
    f32 oneMinusCos = rem - c;
    s32 i;
    for (i = 0; i < 2; i++) {
        f32 ratio = (e[i][i] - c) / oneMinusCos;
        f32 squared = __builtin_fabsf(ratio);
        if (rem < squared) squared = rem;
        else if (squared < 0.0f) squared = 0.0f;
        v[i] = Fpu::Sqrt(squared);
        rem -= squared;
    }
    v[2] = Fpu::Sqrt(rem);
    // A half turn: the off-diagonal elements of the largest component's row give the others' signs
    if (c < -0.9999f) {
        *angle = PI;
        f32 x = v[0];
        f32 y = v[1];
        f32 z = v[2];
        if (x > y) {
            if (x > z) {
                if (e[0][1] < 0.0f) v[1] = -y;
                if (e[0][2] < 0.0f) v[2] = -v[2];
            } else {
                if (e[2][0] < 0.0f) v[0] = -x;
                if (e[2][1] < 0.0f) v[1] = -v[1];
            }
        } else if (y > z) {
            if (e[1][0] < 0.0f) v[0] = -x;
            if (e[1][2] < 0.0f) v[2] = -v[2];
        } else {
            if (e[2][0] < 0.0f) v[0] = -x;
            if (e[2][1] < 0.0f) v[1] = -v[1];
        }
    } else {
        // Otherwise the antisymmetric part gives the signs
        *angle = Arccosine(c);
        if (e[1][0] > e[0][1]) v[2] = -v[2];
        if (e[2][0] < e[0][2]) v[1] = -v[1];
        if (e[2][1] > e[1][2]) v[0] = -v[0];
    }
}

LINKER_REMNANT(func_00188FD0);

// The Euler angles BuildEulerRotationMatrix takes, back from its matrix, in radians: y =
// asin(-m[0][2]) (-pi/2 to pi/2), x = atan2(m[1][2], m[2][2]) and z = atan2(m[0][1], m[0][0]).
// Within 1e-4 of y = +-pi/2 cos y is 0 and only x - z (at +pi/2) or x + z (at -pi/2) is fixed by
// the matrix: x is then 0 and z comes from m[1][0] and m[2][0]. At +pi/2 that z rebuilds the
// matrix; at -pi/2 it is pi less than the z that would (atan2(-m[1][0], -m[2][0])).
void MatrixToEulerAngles(Mat4* self, Vec3* out)
{
    f32 nearQuarterTurn = 1.57069635f; // just under pi/2: beyond it the pitch is singular
    f32 pitch = Arcsine(-self->m[0][2]);
    out->y = pitch;
    if (pitch < nearQuarterTurn) {
        if (-nearQuarterTurn < pitch) {
            out->x = ArctangentOfRatio(self->m[1][2], self->m[2][2]);
            out->z = ArctangentOfRatio(self->m[0][1], self->m[0][0]);
        } else {
            out->x = 0.0f;
            out->z = -ArctangentOfRatio(-self->m[1][0], self->m[2][0]);
        }
    } else {
        out->x = 0.0f;
        out->z = ArctangentOfRatio(-self->m[1][0], self->m[2][0]);
    }
}

// Makes a rotation's rows unit length and perpendicular again: the first row is kept in
// direction, the third rebuilt from the first two, the second from the third and the first.
void OrthonormalizeMatrix(Mat3* m)
{
    Vu0::Q(m->r[0]) = Vu0::DivX(Vu0::Q(m->r[0]), Vu0::Length(Vu0::Q(m->r[0])));
    Vu0::Q(m->r[2]) = Vu0::Cross(Vu0::Q(m->r[0]), Vu0::Q(m->r[1]));
    Vu0::Q(m->r[2]) = Vu0::DivX(Vu0::Q(m->r[2]), Vu0::Length(Vu0::Q(m->r[2])));
    Vu0::Q(m->r[1]) = Vu0::Cross(Vu0::Q(m->r[2]), Vu0::Q(m->r[0]));
    Vu0::Q(m->r[1]) = Vu0::DivX(Vu0::Q(m->r[1]), Vu0::Length(Vu0::Q(m->r[1])));
}

// out = a's transpose times b (a^T b), for 3x3 matrices: column c of a weights b's rows into row c
// of out. For rotations it is the turn that, applied after a, gives b (a (a^T b) = b): the
// rotation from a to b in the parent's axes, as ApproachRotationWithRamp and the blends use it.
void MultiplyTransposedByMatrix3x3(Mat3* a, Mat3* b, Mat3* out)
{
    Mat3 t;
    Vu0::MulTransposed(t, *a, *b);
    *out = t;
}

// out = the inverse of the rigid transform frame (InvertRigidTransform of its rows 0 to 2 and its
// translation row 3) times matrix: frame^-1 matrix, so a row vector goes into frame's local
// coordinates first, then through matrix. For two frames, it carries a point fixed in frame to the
// same local place in matrix's frame.
void MultiplyInverseFrameByMatrix(Mat4A* frame, Mat4A* matrix, Quad16* out)
{
    Quad16 inverse[4];

    InvertRigidTransform(frame->m[3], frame, inverse);
    *(Mat4A*)out = MultiplyMatrices(*matrix, *(Mat4A*)inverse);
}

// The heading of a vector (from x toward y about z, atan2(y, x)) and its elevation above the xy
// plane (atan2(z, sqrt(x^2 + y^2))), in radians, written through the two out pointers.
// ComputeDirectionFromAngles and the x row of BuildYawPitchMatrix go back.
void VectorToAngles(const Vec4* v, f32* heading, f32* elevation)
{
    *heading = ArctangentOfRatio(v->y, v->x);
    *elevation = ArctangentOfRatio(v->z, Fpu::Sqrt(v->x * v->x + v->y * v->y));
}

// The rotation product b a into out: each row of b times a, so b turns first, then a.
static inline void MulRotation(Mat3* out, const Mat3& a, const Mat3& b)
{
    Mat3 r;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vu0::Q(x) = Vu0::RotateUntied(a, Vu0::Q(b.r[0]));
    r.r[0] = x;
    Vu0::Q(y) = Vu0::RotateUntied(a, Vu0::Q(b.r[1]));
    r.r[1] = y;
    Vu0::Q(z) = Vu0::RotateUntied(a, Vu0::Q(b.r[2]));
    r.r[2] = z;
    *out = r;
}

// The frame whose x row points at heading yaw and elevation pitch (VectorToAngles' angles): the
// product Ry(-pitch) Rz(yaw), a turn by -pitch about y (which lifts x toward +z) and then by yaw
// about z. Its rows are (cos p cos y, cos p sin y, sin p), (-sin y, cos y, 0) and
// (-sin p cos y, -sin p sin y, cos p).
void BuildYawPitchMatrix(f32 yaw, f32 pitch, Mat3* out)
{
    Mat3 a;
    Mat3 b;
    BuildAxisAngleMatrix(&g_unitZVector, yaw, &a);
    BuildAxisAngleMatrix(&g_unitYVector, -pitch, &b);
    MulRotation(out, a, b);
}

// Builds a rotation basis whose x row is the direction of x, with world up (z) as the hint for
// its z row (BuildBasisFromXAndZHint).
void BuildBasisFromX(Vec4* x, Mat3* out)
{
    BuildBasisFromXAndZHint(x, &g_unitZVector, out);
}

// Levels a frame: builds the shortest-arc rotation that turns the matrix's z row onto world z
// (into scratch when given) and, when out is given, writes self times it (each row of self turned
// by it), the frame with its z row upright and its x row turned as little as that allows.
void RotateMatrixUpright(Mat3* self, Mat3* scratch, Mat3* out)
{
    Mat3 rotation;
    Mat3 rotated;
    Mat3 product;
    Mat3* upright = scratch ? scratch : &rotation;
    BuildShortestArcRotation(&self->r[2], &g_unitZVector, upright);
    if (out) {
        u128 row0 = Vu0::RotateUntied(*upright, Vu0::Q(self->r[0]));
        u128 row1 = Vu0::RotateUntied(*upright, Vu0::Q(self->r[1]));
        u128 row2 = Vu0::RotateUntied(*upright, Vu0::Q(self->r[2]));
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

LINKER_REMNANT(func_00189430);

// Inverts the n-by-n row-major matrix a into b by Gauss-Jordan elimination with column operations
// on a scratch copy in back memory: in row i the largest entry at or right of the diagonal is the
// pivot (its column swapped in), and the same column operations turn b from the identity into
// a's inverse. Returns 0, b half-worked, when a pivot is 0 (a is singular).
s32 InvertSquareMatrix(s32 n, f32* a, f32* b)
{
    s32 ok = 0;
    PushBackMemoryMark();
    s32 size = n * n * 4;
    f32* m = (f32*)AllocateBackMemory(size);
    CopyMemory(m, a, size);
    s32 i, j, k;
    f32 value;
    // b starts as the identity
    for (i = 0; i < n; i++) {
        for (j = 0; j < n; j++) {
            f32* p = &b[i * n + j];
            if (i == j) *p = 1.0f;
            else *p = 0;
        }
    }
    // Forward elimination: pick the largest pivot of each row, swap columns, clear the entries
    // right of the diagonal
    for (i = 0; i < n; i++) {
        s32 pivot = i;
        s32 row = i * n;
        f32 pivotSize = __builtin_fabsf(m[row + i]);
        for (k = i + 1; k < n; k++) {
            value = __builtin_fabsf(m[row + k]);
            if (pivotSize < value) {
                pivot = k;
                pivotSize = value;
            }
        }
        // A zero pivot column: the matrix is singular
        if (pivotSize == 0.0f) goto done;
        if (pivot != i) {
            for (k = 0; k < n; k++) {
                f32 swapM = m[k * n + i];
                m[k * n + i] = m[k * n + pivot];
                m[k * n + pivot] = swapM;
                f32 swapB = b[k * n + i];
                b[k * n + i] = b[k * n + pivot];
                b[k * n + pivot] = swapB;
            }
        }
        for (j = i + 1; j < n; j++) {
            value = m[i * n + j] / m[i * n + i];
            for (k = 0; k < n; k++) {
                m[k * n + j] -= value * m[k * n + i];
                b[k * n + j] -= value * b[k * n + i];
            }
        }
    }
    // Backward elimination: clear the entries left of the diagonal
    for (i = n - 1; i >= 0; i--) {
        for (j = 0; j < i; j++) {
            value = m[i * n + j] / m[i * n + i];
            for (k = 0; k < n; k++) {
                m[k * n + j] -= value * m[k * n + i];
                b[k * n + j] -= value * b[k * n + i];
            }
        }
    }
    // Divide by the diagonal that is left
    for (i = 0; i < n; i++) {
        value = m[i * n + i];
        for (j = 0; j < n; j++) b[j * n + i] /= value;
    }
    ok = 1;
done:
    PopBackMemoryMark();
    return ok;
}

// Inverts the 3x3 part of a matrix by Gauss-Jordan elimination with column operations and column
// pivoting, as InvertSquareMatrix does, into out (which starts as the identity). Gives 1, or 0
// (with out half-worked) when a pivot is 0, which means the matrix is singular.
s32 InvertMatrix3x3(Matrix3x4* in, Matrix3x4* out)
{
    Matrix3x4 m;
    s32 i, j, k;
    f32 value;
    s32 ok = 0;
    m = *in;
    *(Mat3*)out = g_identityMatrix;
    // Forward elimination: pick the largest pivot of each row, swap columns, clear the entries
    // right of the diagonal
    for (i = 0; i < 3; i++) {
        j = i;
        f32 best = __builtin_fabsf(m.f[i][j]);
        for (k = i + 1; k < 3; k++) {
            value = __builtin_fabsf(m.f[i][k]);
            if (best < value) {
                best = value;
                j = k;
            }
        }
        // A zero pivot column: the matrix is singular
        if (best == 0.0f) goto done;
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

// Inverts a 4x4 matrix (InvertSquareMatrix with size 4).
s32 InvertMatrix4x4(void* src, void* dst)
{
    return InvertSquareMatrix(4, (f32*)src, (f32*)dst);
}

// Builds a rotation basis whose x row is the direction x (normalized; the x axis when shorter than
// 0.0001) and whose z row is x cross hint, normalized, so that the y row (z cross x) is the part
// of the hint perpendicular to x, normalized: the y row lies as near the hint as the x row allows.
// The rows are right-handed (x cross y = z). When the hint is parallel to x (a cross product
// shorter than 0.0001), ComputeUnitPerpendicular gives the z row.
void BuildBasisFromXAndYHint(Vec4* x, Vec4* hint, Mat3* out)
{
    Vec4 perpendicular;
    out->r[0] = *x;
    Vu0::Q(out->r[0]) = Vu0::NormalizeOr(Vu0::Q(out->r[0]), Vu0::Q(g_unitXVector));
    u128 cr = Vu0::Cross(Vu0::Q(out->r[0]), Vu0::Q(*hint));
    Vu0::Q(out->r[2]) = cr;
    Vu0::Q(perpendicular) = cr;
    u128 len = Vu0::Length(cr);
    Vu0::Q(out->r[2]) = Vu0::DivX(cr, len);
    if (Vu0::ToFloat(len) < 0.0001f) {
        ComputeUnitPerpendicular(&out->r[0], &out->r[2]);
    }
    Vu0::Q(out->r[1]) = Vu0::Cross(Vu0::Q(out->r[2]), Vu0::Q(out->r[0]));
}

// Builds a rotation basis whose x row is the direction x (normalized; the x axis when shorter than
// 0.0001) and whose y row is hint cross x, normalized, so that the z row (x cross y) is the part
// of the hint perpendicular to x, normalized: the z row lies as near the hint (the up direction)
// as the x row allows. The rows are right-handed. When the hint is parallel to x (a cross product
// shorter than 0.0001), ComputeUnitPerpendicular gives the y row.
void BuildBasisFromXAndZHint(const Vec4* x, const Vec4* hint, Mat3* out)
{
    Vec4 perpendicular;
    out->r[0] = *x;
    Vu0::Q(out->r[0]) = Vu0::NormalizeOrMoved(Vu0::Q(out->r[0]), Vu0::Q(g_unitXVector));
    u128 cr = Vu0::Cross(Vu0::Q(*hint), Vu0::Q(out->r[0]));
    Vu0::Q(out->r[1]) = cr;
    Vu0::Q(perpendicular) = cr;
    u128 len = Vu0::Length(cr);
    Vu0::Q(out->r[1]) = Vu0::DivX(cr, len);
    if (Vu0::ToFloat(len) < 0.0001f) {
        ComputeUnitPerpendicular(&out->r[0], &out->r[1]);
    }
    Vu0::Q(out->r[2]) = Vu0::Cross(Vu0::Q(out->r[0]), Vu0::Q(out->r[1]));
}

// The rotation that turns the direction of from into that of to: about their cross product, by
// the angle whose cosine is their dot (both made unit, or +z when shorter than 0.0001), a
// positive turn by 0 to pi. When the two are parallel (a cross product shorter than 0.0001) the
// axis is x cross from, or y cross from when that is short too.
void BuildShortestArcRotation(const Vec4* from, const Vec4* to, Mat3* out)
{
    Vec4 a = *from;
    Vec4 b = *to;
    Vec4 axis;
    Vu0::Q(a) = Vu0::NormalizeOr(Vu0::Q(a), Vu0::Q(g_unitZVector));
    u128 bn = Vu0::NormalizeOr(Vu0::Q(b), Vu0::Q(g_unitZVector));
    Vu0::Set(b, bn);
    *(u128*)&axis = Vu0::Cross(Vu0::Q(a), bn);
    f32 len = Vu0::ToFloat(Vu0::Length(*(u128*)&axis));
    if (len < 0.0001f) {
        *(u128*)&axis = Vu0::Cross(Vu0::Q(g_unitXVector), Vu0::Q(a));
        len = Vu0::ToFloat(Vu0::Length(*(u128*)&axis));
        if (len < 0.0001f) {
            *(u128*)&axis = Vu0::Cross(Vu0::Q(g_unitYVector), Vu0::Q(a));
            len = Vu0::ToFloat(Vu0::Length(*(u128*)&axis));
        }
    }
    u128 cosine = Vu0::Dot(Vu0::Q(a), Vu0::Q(b));
    *(u128*)&axis = Vu0::DivX(*(u128*)&axis, Vu0::Scalar(len));
    f32 angle = Arccosine(Vu0::ToFloatMoved(cosine));
    BuildAxisAngleMatrix(&axis, angle, out);
}

// Fills a perspective projection matrix for a view looking along +z: a row vector (x, y, z, 1)
// goes to (scaleX x + offsetX z, scaleY y + offsetY z, A z + B, z), with A = (near + far) /
// (near - far) and B = near (1 - A), so after the divide by w = z the depth is 1 at z = near and
// -1 at z = far, and x and y become scale x / z + offset.
void BuildProjectionMatrix(Mat4* self, f32 scaleX, f32 scaleY, f32 offsetX, f32 offsetY, f32 nearValue, f32 farValue)
{
    FillMemory(self, 0, sizeof(*self));
    f32 value = (nearValue + farValue) / (nearValue - farValue);
    self->m[0][0] = scaleX;
    self->m[2][0] = offsetX;
    self->m[1][1] = scaleY;
    self->m[2][1] = offsetY;
    self->m[2][2] = value;
    self->m[3][2] = nearValue * (1.0f - value);
    self->m[2][3] = 1.0f;
}

// Builds the transform that scales by factor on all axes about a point, without rotation.
void BuildUniformScaleAboutPoint(void* point, void* out, f32 factor)
{
    Quad16 scale;
    Vu0::Q(scale) = Vu0::Splat(factor);
    BuildScaleAboutFrame((Vec4*)point, 0, (f32*)&scale, (Mat4A*)out);
}

// A matrix of zeros.
static inline void ClearMatrix(Mat4A* m)
{
    FillMemory(m, 0, sizeof(*m));
}

// The transform that scales by scale along the axes of the frame of rotation rot at pos (the
// origin and identity when they are null): back into the frame, scaled, out again.
void BuildScaleAboutFrame(Vec4* pos, Mat3* rot, f32* scale, Mat4A* out)
{
    Mat4A frame;
    Mat4A inverse;
    Mat4A scaling;
    Mat4A step;

    if (pos == 0)
        pos = (Vec4*)&g_zeroVector;
    if (rot == 0)
        rot = (Mat3*)&g_identityMatrix;
    BuildMatrixFromRotationAndTranslation(pos, rot, &frame);
    InvertRigidTransform(pos, rot, (Quad16*)&inverse);
    ClearMatrix(&scaling);
    scaling.m[0][0] = scale[0];
    scaling.m[1][1] = scale[1];
    scaling.m[2][2] = scale[2];
    scaling.m[3][3] = 1.0f;
    step = MultiplyMatrices(scaling, inverse);
    *out = MultiplyMatrices(frame, step);
}

// The rotation that turns a into the direction of b, about their cross product made unit (x
// when the two are parallel), by the angle whose sine and cosine are the cross product's length
// and the dot over the lengths' product; the identity when either is shorter than 1e-4.
void BuildRotationBetweenVectors(Vec4* a, Vec4* b, f32* m)
{
    Vec4 axis;
    f32 lengthA = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(*a)));
    f32 lengthB = Vu0::ToFloatMoved(Vu0::Length(Vu0::Q(*b)));
    if (lengthA < 0.0001f || lengthB < 0.0001f) {
        *(Mat3*)m = g_identityMatrix;
        return;
    }
    u128 cross = Vu0::Cross(Vu0::Q(*a), Vu0::Q(*b));
    u128 crossLength = Vu0::Length(cross);
    const Vec4* fallback = &g_unitXVector;
    Vu0::Q(axis) = cross;
    if (Vu0::ToFloat(crossLength) < 0.0001f) {
        axis = *fallback;
    } else {
        Vu0::Q(axis) = Vu0::DivX(cross, crossLength);
    }
    // Then Rodrigues' formula, as BuildAxisAngleMatrix builds it, with the sine and cosine of the
    // angle between the two
    f32 lengths = lengthA * lengthB;
    f32 sine = Vu0::ToFloatMoved(crossLength) / lengths;
    f32 cosine = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(*a), Vu0::Q(*b))) / lengths;
    f32 (*rot)[4] = (f32 (*)[4])m;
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
