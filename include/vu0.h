// SPDX-License-Identifier: CC0-1.0
// Vector math on the EE's second coprocessor, VU0: each helper is one short instruction sequence.
//
// Values. A vector is a u128 or a Vec, four floats x, y, z, w. One in memory is any 16-byte object aligned to
// 16, read and written whole through Q, V or Set. A scale is a vector of which only x counts: Scalar and its
// kin make one from a float, and pass it through memory as an s128 (*(u128*)&(s128)r). A lane that a helper's
// comment does not mention is undefined.
//
// Arithmetic is the hardware's, not IEEE: results round toward 0, denormals are 0, and there is no infinity or
// NaN: what overflows is the largest float of its sign.
//
// There are several ways in and out for the same float, by where it comes from or goes to: a general register, an
// FPU register or memory.
#ifndef VU0_H
#define VU0_H

#include "common.h"
#include "u128.h"

typedef int s128 __attribute__((mode(TI)));

struct Vu0 {
    // A 16-byte object as one value.
    template <class T> static u128& Q(T& v) { return *(u128*)&v; }
    template <class T> static const u128& Q(const T& v) { return *(const u128*)&v; }

    // Stores all of a vector.
    template <class T> static void Set(T& v, u128 x) { *(u128*)&v = x; }

    // 0 in every lane.
    static u128 Zero()
    {
        u128 r;
        __asm__("vsub.xyzw %0, vf0, vf0" : "=j"(r));
        return r;
    }

    // 1 in every lane.
    static u128 Ones()
    {
        u128 r;
        __asm__("vmaxw.xyzw %0, vf0, vf0w" : "=j"(r));
        return r;
    }

    // A copy.
    static u128 Copy(u128 a)
    {
        u128 r;
        __asm__("vmove.xyzw %0, %1" : "=j"(r) : "j"(a));
        return r;
    }

    static u128 Add(u128 a, u128 b)
    {
        u128 r;
        __asm__("vadd.xyzw %0, %1, %2" : "=j"(r) : "j"(a), "j"(b));
        return r;
    }

    static u128 Sub(u128 a, u128 b)
    {
        u128 r;
        __asm__("vsub.xyzw %0, %1, %2" : "=j"(r) : "j"(a), "j"(b));
        return r;
    }

    // f in x.
    static u128 FromFloat(f32 f)
    {
        u128 r;
        __asm__("qmtc2 %1, %0" : "=j"(r) : "r"(f));
        return r;
    }

    // The same as FromFloat.
    static u128 LoadX(f32 f)
    {
        u128 r;
        __asm__("qmtc2 %1, %0" : "=j"(r) : "rV"(f));
        return r;
    }

    // A scale, for the X helpers below.
    static u128 Scalar(f32 f)
    {
        u128 r = FromFloat(f);
        return *(u128*)&(s128)r;
    }

    // The same as Scalar.
    static u128 LoadScalar(const f32 f)
    {
        u128 r;
        __asm__("qmtc2 %1, %0" : "=j"(r) : "rV"(f));
        return *(u128*)&(s128)r;
    }

    // The same for a float taken by reference.
    static u128 LoadScalarRef(const f32& f)
    {
        u128 r;
        __asm__("qmtc2 %1, %0" : "=j"(r) : "rV"(*(const u32*)&f));
        return *(u128*)&(s128)r;
    }

    // x, on its way to memory or a comparison.
    static f32 ToFloat(u128 a)
    {
        f32 r;
        __asm__("qmfc2 %0, %1" : "=r"(r) : "j"(a));
        return r;
    }

    // x, in an FPU register for more arithmetic.
    static f32 ToFpuFloat(u128 a)
    {
        f32 r;
        __asm__("mtc1 %1, %0" : "=f"(r) : "*r"(a));
        return r;
    }

    // The bits of x.
    static u32 ToBits(u128 a)
    {
        u32 r;
        __asm__("qmfc2 %0, %1" : "=r"(r) : "j"(a));
        return r;
    }

    // Stores x.
    template <class T> static void StoreX(T& dst, u128 a)
    {
        __asm__("sw %1, %0" : "=m"(dst) : "*r"(a));
    }

    // Stores x from its bits.
    template <class T> static void StoreX(T& dst, u32 bits)
    {
        __asm__("sw %1, %0" : "=m"(dst) : "r"(bits));
    }

    // y.
    static f32 ToFloatY(u128 a)
    {
        f32 r;
        __asm__("prot3w %0, %1" : "=r"(r) : "r"(a));
        return r;
    }

    // z.
    static f32 ToFloatZ(u128 a)
    {
        f32 r;
        __asm__("pextuw %0, $0, %1" : "=r"(r) : "r"(a));
        return r;
    }

    // The rows of a 3x3 matrix.
    struct __attribute__((aligned(16))) Rows {
        u128 r[3];
    };

    // The transpose of a 3x3 matrix, its rows' w 0.
    static Rows Transpose(const Rows& m);

    // f in every lane. It wrecks the register f came in.
    static u128 Splat(f32 f)
    {
        u128 r;
        __asm__("pextlw %1, %1, %1\n\tpextlw %0, %1, %1" : "=r"(r) : "r"(f));
        return r;
    }

    // Three floats in x, y and z.
    static u128 FromFloats(f32 x, f32 y, f32 z)
    {
        u128 r, w;
        __asm__("mfc1 %0, %2\n\tmfc1 %1, %3\n\tpextlw %0, %1, %0\n\tmfc1 %1, %4\n\tpcpyld %0, %1, %0"
                : "=&r"(r), "=&r"(w) : "f"(x), "f"(y), "f"(z));
        return *(u128*)&(s128)r;
    }

    // a times s's x.
    static u128 MulX(u128 a, u128 s)
    {
        u128 r;
        __asm__("vmulx.xyzw %0, %2, %1x" : "=j"(r) : "j"(s), "j"(a));
        return r;
    }

    // The opposite of a vector.
    static u128 Negate(u128 v) { return MulX(v, Scalar(-1.0f)); }

    // a + b s.x; w comes out 1 too large.
    static u128 MulAddX(u128 a, u128 b, u128 s)
    {
        u128 r;
        __asm__("vadda.xyzw ACC, %1, vf0\n\tvmaddx.xyzw %0, %3, %2x" : "=j"(r) : "j"(a), "j"(s), "j"(b));
        return r;
    }

    // a + b s.x + c t.x, each scale after its vector; w comes out 1 too large.
    static u128 MulAddX2(u128 a, u128 b, u128 s, u128 c, u128 t)
    {
        u128 r;
        __asm__("vadda.xyzw ACC, %1, vf0\n\tvmaddax.xyzw ACC, %2, %3x\n\tvmaddx.xyzw %0, %4, %5x"
                : "=j"(r) : "j"(a), "j"(b), "j"(s), "j"(c), "j"(t));
        return r;
    }

    // The same with each scale before its vector.
    static u128 MulAddX2WeightFirst(u128 a, u128 s, u128 b, u128 t, u128 c)
    {
        u128 r;
        __asm__("vadda.xyzw ACC, %1, vf0\n\tvmaddax.xyzw ACC, %2, %3x\n\tvmaddx.xyzw %0, %4, %5x"
                : "=j"(r) : "j"(a), "j"(b), "j"(s), "j"(c), "j"(t));
        return r;
    }

    // a + b s.x + c t.x + d u.x, each scale before its vector; w comes out 1 too large.
    static u128 MulAddX3WeightFirst(u128 a, u128 s, u128 b, u128 t, u128 c, u128 u, u128 d)
    {
        u128 r;
        __asm__("vadda.xyzw ACC, %1, vf0\n\tvmaddax.xyzw ACC, %2, %3x\n\tvmaddax.xyzw ACC, %4, %5x\n\t"
                "vmaddx.xyzw %0, %6, %7x"
                : "=j"(r) : "j"(a), "j"(b), "j"(s), "j"(c), "j"(t), "j"(d), "j"(u));
        return r;
    }

    // The dot product of xyz, in x.
    static u128 Dot(u128 a, u128 b)
    {
        u128 r, one;
        __asm__("vmul.xyz %0, %2, %3\n\tvaddw.x %1, vf0, vf0w\n\tvadday.x ACC, %0, %0y\n\tvmaddz.x %0, %1, %0z"
                : "=j"(r), "=j"(one) : "j"(a), "j"(b));
        return r;
    }

    // The dot product of xy, in x.
    static u128 DotXY(u128 a, u128 b)
    {
        u128 r;
        __asm__("vmul.xy %0, %1, %2\n\tvaddy.x %0, %0, %0y" : "=j"(r) : "j"(a), "j"(b));
        return r;
    }

    // The square root of |x|, in x.
    static u128 Sqrt(u128 a)
    {
        u128 r;
        __asm__("vsqrt Q, %1x\n\tvwaitq\n\tvaddq.x %0, vf0, Q" : "=j"(r) : "j"(a));
        return r;
    }

    // a times the reciprocal of s's x; that of 0 is the largest float.
    static u128 DivX(u128 a, u128 s)
    {
        u128 r;
        __asm__("vdiv Q, vf0w, %1x\n\tvwaitq\n\tvmulq.xyzw %0, %2, Q" : "=j"(r) : "j"(s), "j"(a));
        return r;
    }

    // The length of xyz, in x.
    static u128 Length(u128 v)
    {
        return Sqrt(Dot(v, v));
    }

    // The length of xy, in x.
    static u128 LengthXY(u128 v)
    {
        return Sqrt(DotXY(v, v));
    }

    // v at length 1. v must have a length.
    static u128 Normalize(u128 v)
    {
        return DivX(v, Length(v));
    }

    // v at length 1, or fallback for a v of almost no length.
    static u128 NormalizeOr(u128 v, u128 fallback)
    {
        u128 len = Length(v);
        if (ToFpuFloat(len) < 0.0001f) {
            return fallback;
        }
        return DivX(v, len);
    }

    // The cross product a x b, its w 0.
    static u128 Cross(u128 a, u128 b)
    {
        u128 r;
        __asm__("vopmula.xyz ACC, %1, %2\n\tvopmsub.xyz %0, %2, %1\n\tvsub.w %0, %0, %0"
                : "=j"(r) : "j"(a), "j"(b));
        return r;
    }

    // The smaller of each of x, y and z.
    static u128 Min(u128 a, u128 b)
    {
        u128 r;
        __asm__("vmini.xyz %0, %1, %2" : "=j"(r) : "j"(a), "j"(b));
        return r;
    }

    // The larger of each of x, y and z.
    static u128 Max(u128 a, u128 b)
    {
        u128 r;
        __asm__("vmax.xyz %0, %1, %2" : "=j"(r) : "j"(a), "j"(b));
        return r;
    }

    // v through a 3x3 matrix: x times row 0 plus y times row 1 plus z times row 2. Keeps v's w.
    template <class M> static u128 Rotate(const M& m, u128 v)
    {
        const u128* r = (const u128*)&m;
        u128 out;
        __asm__("vmulax.xyz ACC, %1, %4x\n\tvmadday.xyz ACC, %2, %4y\n\tvmaddz.xyz %0, %3, %4z"
                : "=j"(out) : "j"(r[0]), "j"(r[1]), "j"(r[2]), "0"(v));
        return out;
    }

    // v through the 3x3 matrix of three rows.
    static u128 RotateRows(u128 r0, u128 r1, u128 r2, u128 v)
    {
        u128 out;
        __asm__("vmulax.xyz ACC, %1, %4x\n\tvmadday.xyz ACC, %2, %4y\n\tvmaddz.xyz %0, %3, %4z"
                : "=j"(out) : "j"(r0), "j"(r1), "j"(r2), "j"(v));
        return out;
    }

    // v through a 4x4 matrix whose row 3 is a translation: a point with w 1, a direction with w 0.
    template <class M> static u128 Transform(const M& m, u128 v, f32 w)
    {
        const u128* r = (const u128*)&m;
        u128 s = Scalar(w);
        u128 out;
        __asm__("vmulax.xyz ACC, %1, %5x\n\tvmadday.xyz ACC, %2, %5y\n\tvmaddaz.xyz ACC, %3, %5z\n\t"
                "vmaddx.xyz %0, %4, %6x"
                : "=j"(out) : "j"(r[0]), "j"(r[1]), "j"(r[2]), "j"(r[3]), "j"(v), "j"(s));
        return out;
    }

    // The same through a matrix given as four rows.
    static u128 TransformRows(u128 r0, u128 r1, u128 r2, u128 r3, u128 v, f32 w)
    {
        u128 s = Scalar(w);
        u128 out;
        __asm__("vmulax.xyz ACC, %1, %5x\n\tvmadday.xyz ACC, %2, %5y\n\tvmaddaz.xyz ACC, %3, %5z\n\t"
                "vmaddx.xyz %0, %4, %6x"
                : "=j"(out) : "j"(r0), "j"(r1), "j"(r2), "j"(r3), "j"(v), "j"(s));
        return out;
    }

    // The 4-vector v through the 4x4 matrix of four rows, all lanes.
    static u128 Transform4(u128 m0, u128 m1, u128 m2, u128 m3, u128 v)
    {
        u128 out;
        __asm__("vmulax.xyzw ACC, %1, %5x\n\tvmadday.xyzw ACC, %2, %5y\n\tvmaddaz.xyzw ACC, %3, %5z\n\t"
                "vmaddw.xyzw %0, %4, %5w"
                : "=j"(out) : "j"(m0), "j"(m1), "j"(m2), "j"(m3), "j"(v));
        return out;
    }

    // The product a^T b of two 3x3 matrices.
    template <class M> static void MulTransposed(M& out, const M& a, const M& b)
    {
        const u128* p = (const u128*)&a;
        const u128* q = (const u128*)&b;
        u128 b0 = q[0], b1 = q[1], b2 = q[2];
        u128 a0 = p[0], a1 = p[1], a2 = p[2];
        u128* r = (u128*)&out;
        __asm__("vmulax.xyzw ACC, %1, %4x\n\tvmaddax.xyzw ACC, %2, %5x\n\tvmaddx.xyzw %0, %3, %6x"
                : "=j"(r[0]) : "j"(b0), "j"(b1), "j"(b2), "j"(a0), "j"(a1), "j"(a2));
        __asm__("vmulay.xyzw ACC, %1, %4y\n\tvmadday.xyzw ACC, %2, %5y\n\tvmaddy.xyzw %0, %3, %6y"
                : "=j"(r[1]) : "j"(b0), "j"(b1), "j"(b2), "j"(a0), "j"(a1), "j"(a2));
        __asm__("vmulaz.xyzw ACC, %1, %4z\n\tvmaddaz.xyzw ACC, %2, %5z\n\tvmaddz.xyzw %0, %3, %6z"
                : "=j"(r[2]) : "j"(b0), "j"(b1), "j"(b2), "j"(a0), "j"(a1), "j"(a2));
    }

    // v through the transpose of a 3x3 matrix: its dot product with each row. Undoes Rotate for a rotation.
    template <class M> static u128 RotateTransposed(const M& m, u128 v)
    {
        const u128* r = (const u128*)&m;
        u128 out, p0, p1, p2, one;
        __asm__("vmul.xyzw %2, %5, %8\n\tvmaxw.xyzw %1, vf0, vf0w\n\tvmul.xyzw %3, %6, %8\n\tvmul.xyzw %4, %7, %8\n\t"
                "vadday.x ACC, %2, %2y\n\tvmaddz.x %0, %1, %2z\n\tvaddax.y ACC, %3, %3x\n\tvmaddz.y %0, %1, %3z\n\t"
                "vaddax.z ACC, %4, %4x\n\tvmaddy.z %0, %1, %4y"
                : "=&j"(out), "=&j"(one), "=&j"(p0), "=&j"(p1), "=&j"(p2)
                : "j"(r[0]), "j"(r[1]), "j"(r[2]), "j"(v));
        return out;
    }

    // a s.x + b t.x.
    static u128 MulXSum(u128 a, u128 s, u128 b, u128 t)
    {
        u128 r;
        __asm__("vmulax.xyzw ACC, %2, %1x\n\tvmaddx.xyzw %0, %4, %3x" : "=j"(r) : "j"(s), "j"(a), "j"(t), "j"(b));
        return r;
    }

    // A scale from a float in an FPU register.
    static u128 ScalarInGpr(f32 f)
    {
        u128 r;
        __asm__("mfc1 %0, %1" : "=r"(r) : "f"(f));
        const s128& slot = (s128)r;
        return *(const u128*)&slot;
    }

    // The same for a float still in memory.
    static u128 LoadScalarInGpr(const f32& f)
    {
        u128 r;
        __asm__("lw %0, %1" : "=r"(r) : "m"(f));
        const s128& slot = (s128)r;
        return *(const u128*)&slot;
    }

    // The same value as Scalar(f).
    static u128 ScalarFromGpr(f32 f)
    {
        u128 r;
        __asm__("move %0, %1" : "=r"(r) : "r"(f));
        const s128& slot = (s128)r;
        return *(const u128*)&slot;
    }

    // Which of four planes a sphere at v of radius s.x reaches the inner side of, wholly or in part: 0x80, 0x40,
    // 0x20 and 0x10. The planes' normals are the columns of the rows r0, r1 and r2, all through the
    // origin and pointing out of the view; ones is Ones(). When a sphere touches a plane exactly, lower bits are set
    // too.
    static u32 PlaneSigns(u128 r0, u128 r1, u128 r2, u128 v, u128 ones, u128 s)
    {
        u32 flags;
        __asm__("vmulax.xyzw ACC, %1, %4x\n\tvmadday.xyzw ACC, %2, %4y\n\tvmaddaz.xyzw ACC, %3, %4z\n\t"
                "vmsubax.xyzw ACC, %5, %6x\n\tvnop\n\tvnop\n\tvnop\n\tvnop\n\tcfc2 %0, $vi17"
                : "=r"(flags) : "j"(r0), "j"(r1), "j"(r2), "j"(v), "j"(ones), "j"(s));
        return flags;
    }

    // a s.x + b t.x + c u.x.
    static u128 MulXSum3(u128 a, u128 s, u128 b, u128 t, u128 c, u128 u)
    {
        u128 r;
        __asm__("vmulax.xyzw ACC, %2, %1x\n\tvmaddax.xyzw ACC, %3, %4x\n\tvmaddx.xyzw %0, %5, %6x"
                : "=j"(r) : "j"(s), "j"(a), "j"(b), "j"(t), "j"(c), "j"(u));
        return r;
    }

    // a s.x + b t.x + c u.x + d v.x.
    static u128 MulXSum4(u128 a, u128 s, u128 b, u128 t, u128 c, u128 u, u128 d, u128 v)
    {
        u128 r;
        __asm__("vmulax.xyzw ACC, %2, %1x\n\tvmaddax.xyzw ACC, %3, %4x\n\tvmaddax.xyzw ACC, %5, %6x\n\t"
                "vmaddx.xyzw %0, %7, %8x"
                : "=j"(r) : "j"(s), "j"(a), "j"(b), "j"(t), "j"(c), "j"(u), "j"(d), "j"(v));
        return r;
    }

    // Rotate, for a matrix read as Vecs.
    template <class M> static u128 RotateVecRows(const M& m, u128 v);

    // RotateTransposed, for a matrix read as Vecs.
    template <class M> static u128 RotateTransposedVecRows(const M& m, u128 v);

    // Rotate, without keeping w.
    template <class M> static u128 RotateXyz(const M& m, u128 v)
    {
        const u128* r = (const u128*)&m;
        return RotateRows(r[0], r[1], r[2], v);
    }

    // A vector as a type of its own. The functions on it do what the u128 ones of the same name do.
    struct Vec {
        u128 q;

        // A 16-byte object as a value.
        template <class T> static Vec Of(const T& v)
        {
            Vec r;
            r.q = *(const u128*)&v;
            return r;
        }

        static Vec Scalar(f32 f)
        {
            Vec r;
            r.q = Vu0::Scalar(f);
            return r;
        }

        static Vec ScalarInGpr(f32 f)
        {
            Vec r;
            r.q = Vu0::ScalarInGpr(f);
            return r;
        }

        static Vec LoadScalar(const f32 f)
        {
            Vec r;
            r.q = Vu0::LoadScalar(f);
            return r;
        }

        static Vec Splat(f32 f)
        {
            Vec r;
            r.q = Vu0::Splat(f);
            return r;
        }

        static Vec Zero()
        {
            Vec r;
            r.q = Vu0::Zero();
            return r;
        }

        static Vec FromFloat(f32 f)
        {
            Vec r;
            r.q = Vu0::FromFloat(f);
            return r;
        }
    };

    // A 16-byte object as a Vec.
    template <class T> static Vec& V(T& v) { return *(Vec*)&v; }
    template <class T> static const Vec& V(const T& v) { return *(const Vec*)&v; }

    template <class T> static void Set(T& v, Vec x) { *(Vec*)&v = x; }

    static Vec Sub(Vec a, Vec b)
    {
        Vec r;
        r.q = Sub(a.q, b.q);
        return r;
    }

    static Vec Add(Vec a, Vec b)
    {
        Vec r;
        r.q = Add(a.q, b.q);
        return r;
    }

    static Vec DivX(Vec a, Vec s)
    {
        Vec r;
        r.q = DivX(a.q, s.q);
        return r;
    }

    static Vec MulX(Vec a, Vec s)
    {
        Vec r;
        r.q = MulX(a.q, s.q);
        return r;
    }

    static Vec Negate(Vec v)
    {
        Vec r;
        r.q = Negate(v.q);
        return r;
    }

    static Vec Dot(Vec a, Vec b)
    {
        Vec r;
        r.q = Dot(a.q, b.q);
        return r;
    }

    static Vec Length(Vec a)
    {
        Vec r;
        r.q = Length(a.q);
        return r;
    }

    static Vec DotXY(Vec a, Vec b)
    {
        Vec r;
        r.q = DotXY(a.q, b.q);
        return r;
    }

    static Vec LengthXY(Vec a)
    {
        Vec r;
        r.q = LengthXY(a.q);
        return r;
    }

    static Vec Sqrt(Vec a)
    {
        Vec r;
        r.q = Sqrt(a.q);
        return r;
    }

    static Vec Min(Vec a, Vec b)
    {
        Vec r;
        r.q = Min(a.q, b.q);
        return r;
    }

    static Vec Max(Vec a, Vec b)
    {
        Vec r;
        r.q = Max(a.q, b.q);
        return r;
    }

    static Vec Cross(Vec a, Vec b)
    {
        Vec r;
        r.q = Cross(a.q, b.q);
        return r;
    }

    static Vec MulAddX(Vec a, Vec b, Vec s)
    {
        Vec r;
        r.q = MulAddX(a.q, b.q, s.q);
        return r;
    }

    static Vec Normalize(Vec v)
    {
        return DivX(v, Length(v));
    }

    static Vec NormalizeOr(Vec v, Vec fallback)
    {
        Vec r;
        u128 len = Length(v.q);
        if (ToFpuFloat(len) < 0.0001f) {
            r = fallback;
        } else {
            r.q = DivX(v.q, len);
        }
        return r;
    }

    static Vec MulXSum(Vec a, Vec s, Vec b, Vec t)
    {
        Vec r;
        r.q = MulXSum(a.q, s.q, b.q, t.q);
        return r;
    }

    static Vec MulXSum3(Vec a, Vec s, Vec b, Vec t, Vec c, Vec u)
    {
        Vec r;
        r.q = MulXSum3(a.q, s.q, b.q, t.q, c.q, u.q);
        return r;
    }

    static Vec MulXSum4(Vec a, Vec s, Vec b, Vec t, Vec c, Vec u, Vec d, Vec v)
    {
        Vec r;
        r.q = MulXSum4(a.q, s.q, b.q, t.q, c.q, u.q, d.q, v.q);
        return r;
    }

    template <class M> static Vec Rotate(const M& m, Vec v)
    {
        Vec r;
        r.q = Rotate(m, v.q);
        return r;
    }

    static Vec MulAddX2(Vec a, Vec b, Vec s, Vec c, Vec t)
    {
        Vec r;
        r.q = MulAddX2(a.q, b.q, s.q, c.q, t.q);
        return r;
    }

    static Vec MulAddX2WeightFirst(Vec a, Vec s, Vec b, Vec t, Vec c)
    {
        Vec r;
        r.q = MulAddX2WeightFirst(a.q, s.q, b.q, t.q, c.q);
        return r;
    }

    static Vec MulAddX3WeightFirst(Vec a, Vec s, Vec b, Vec t, Vec c, Vec u, Vec d)
    {
        Vec r;
        r.q = MulAddX3WeightFirst(a.q, s.q, b.q, t.q, c.q, u.q, d.q);
        return r;
    }

    template <class M> static Vec RotateXyz(const M& m, Vec v)
    {
        Vec r;
        r.q = RotateXyz(m, v.q);
        return r;
    }

    template <class M> static Vec RotateTransposed(const M& m, Vec v)
    {
        Vec r;
        r.q = RotateTransposed(m, v.q);
        return r;
    }

    static f32 ToFpuFloat(Vec a)
    {
        return ToFpuFloat(a.q);
    }

    static f32 ToFloatY(Vec a)
    {
        return ToFloatY(a.q);
    }

    static f32 ToFloatZ(Vec a)
    {
        return ToFloatZ(a.q);
    }

    static f32 ToFloat(Vec a)
    {
        return ToFloat(a.q);
    }

    // The part of v along an axis of length 1.
    static u128 PartAlong(u128 v, u128 axis) { return MulX(axis, Dot(v, axis)); }
    static Vec PartAlong(Vec v, Vec axis) { return MulX(axis, Dot(v, axis)); }

    // What is left of v without that part, at right angles to the axis.
    static u128 PartAcross(u128 v, u128 axis) { return Sub(v, MulX(axis, Dot(v, axis))); }
    static Vec PartAcross(Vec v, Vec axis) { return Sub(v, MulX(axis, Dot(v, axis))); }

    // The distance between two points.
    template <class T> static f32 Distance(const T& a, const T& b)
    {
        Vec pointA = Vec::Of(a);
        Vec pointB = Vec::Of(b);
        return ToFloat(Length(Sub(pointA, pointB)));
    }

    // The distance between two points in the xy plane, the ground.
    template <class T> static f32 DistanceXY(const T& a, const T& b)
    {
        return ToFpuFloat(LengthXY(Sub(Vec::Of(a), Vec::Of(b))));
    }

    // The square of the distance between two points.
    template <class T> static f32 DistanceSquared(const T& a, const T& b)
    {
        Vec d = Sub(Vec::Of(a), Vec::Of(b));
        return ToFpuFloat(Dot(d, d));
    }

    // Whether two points are nearer to each other than a distance.
    template <class T> static bool IsWithinDistance(const T& a, const T& b, f32 distance)
    {
        return DistanceSquared(a, b) < distance * distance;
    }

    // Whether two points are farther from each other than a distance.
    template <class T> static bool IsBeyondDistance(const T& a, const T& b, f32 distance)
    {
        return distance * distance < DistanceSquared(a, b);
    }

    // The square of the distance between two points in the xy plane.
    template <class T> static f32 DistanceXYSquared(const T& a, const T& b)
    {
        Vec d = Sub(Vec::Of(a), Vec::Of(b));
        return ToFpuFloat(DotXY(d, d));
    }

    // The point a fraction t of the way from a to b.
    template <class T> static u128 PointBetween(const T& a, const T& b, f32 t)
    {
        return MulXSum(Q(a), Scalar(1.0f - t), Q(b), Scalar(t));
    }

    // PointBetween with b's term first: the last bit can differ. Use PointBetween unless a result must stay the same.
    template <class T> static u128 PointBetweenEndFirst(const T& a, const T& b, f32 t)
    {
        return MulXSum(Q(b), Scalar(t), Q(a), Scalar(1.0f - t));
    }

    // PointBetween, as a Vec.
    template <class T> static Vec PointBetweenAsVec(const T& a, const T& b, f32 t)
    {
        Vec startWeight = Vec::Scalar(1.0f - t);
        Vec start = Vec::Of(a);
        Vec endWeight = Vec::Scalar(t);
        Vec end = Vec::Of(b);
        return MulXSum(start, startWeight, end, endWeight);
    }

    // Running VU0's own programs (src/vu/vu0.vsm), which read and write fixed registers. A program runs on by itself
    // until something waits for it. Each helper is one instruction, volatile with a memory clobber so that they keep
    // their order with each other and with the loads and stores around them. The light tests (CollectLightsForSphere)
    // are run through LoadVf, CallMs, MoveToVi, ReadViWait and NextLightGroup, the particle program (StepParticlesVu0)
    // through ParticleStep.

    // Loads the vector register vfN.
    template <int N> static void LoadVf(const void* p)
    {
        __asm__ volatile("lqc2 $vf%1, %0" : : "m"(*(const u128*)p), "i"(N) : "memory");
    }

    // Starts the program at address N.
    template <int N> static void CallMs()
    {
        __asm__ volatile("vcallms %0" : : "i"(N) : "memory");
    }

    // Sets the integer register viN, without waiting.
    template <int N> static void MoveToVi(u32 v)
    {
        __asm__ volatile("ctc2.ni %0, $vi%1" : : "r"(v), "i"(N) : "memory");
    }

    // Waits for the program to end, then reads viN. vi0 is always 0, for the wait alone.
    template <int N> static u32 ReadViWait()
    {
        u32 r;
        __asm__ volatile("cfc2.i %0, $vi%1" : "=r"(r) : "i"(N) : "memory");
        return r;
    }

    // Between two runs of a light test (the programs at 0x60 and 0x168): waits for the last one and names the group of
    // lights the next one tests, count of them from firstSlot. Returns the last one's result, a bit for each light
    // that reaches the sphere, the group's last light in bit 0.
    static u32 NextLightGroup(u32 firstSlot, u32 count)
    {
        u32 mask;
        __asm__("ctc2.i %1, $vi3\n\tctc2.ni %2, $vi4\n\tcfc2.ni %0, $vi2\n\tvnop" : "=r"(mask) : "r"(firstSlot), "r"(count));
        return mask;
    }

    // The particle program at 0x10, which moves one particle by a time step and widens the particles' bounds to hold
    // it.
    struct ParticleStep {
        // Starts it on the first particle, with the step matrix, the time step (a scale) and the bounds to widen.
        static void Start(u128 row0, u128 row1, u128 row2, u128 row3, u128 timeStep, u128 boundsMin, u128 boundsMax,
                          u128 velocity, u128 pos)
        {
            register u128 vf31 __asm__("vf31") = row0;
            register u128 vf30 __asm__("vf30") = row1;
            register u128 vf29 __asm__("vf29") = row2;
            register u128 vf28 __asm__("vf28") = row3;
            register u128 vf27 __asm__("vf27") = timeStep;
            register u128 vf26 __asm__("vf26") = boundsMin;
            register u128 vf25 __asm__("vf25") = boundsMax;
            register u128 vf24 __asm__("vf24") = velocity;
            register u128 vf23 __asm__("vf23") = pos;
            __asm__ volatile("vcallms 0x10" : : "j"(vf31), "j"(vf30), "j"(vf29), "j"(vf28), "j"(vf27), "j"(vf26),
                             "j"(vf25), "j"(vf24), "j"(vf23));
        }

        // Starts it on another particle; the rest stays.
        static void Next(u128 velocity, u128 pos)
        {
            register u128 vf31 __asm__("vf31");
            register u128 vf30 __asm__("vf30");
            register u128 vf29 __asm__("vf29");
            register u128 vf28 __asm__("vf28");
            register u128 vf27 __asm__("vf27");
            register u128 vf26 __asm__("vf26");
            register u128 vf25 __asm__("vf25");
            register u128 vf24 __asm__("vf24") = velocity;
            register u128 vf23 __asm__("vf23") = pos;
            __asm__ volatile("vcallms 0x10" : : "j"(vf31), "j"(vf30), "j"(vf29), "j"(vf28), "j"(vf27), "j"(vf26),
                             "j"(vf25), "j"(vf24), "j"(vf23));
        }

        // Waits for it to end.
        static void Wait()
        {
            __asm__ volatile("cfc2.i $2, $vi0");
        }

        // The particle it moved.
        static void Results(u128& velocity, u128& pos)
        {
            register u128 vf22 __asm__("vf22");
            register u128 vf21 __asm__("vf21");
            velocity = vf22;
            pos = vf21;
        }

        // The bounds so far.
        static void Bounds(u128& boundsMin, u128& boundsMax)
        {
            register u128 vf26 __asm__("vf26");
            register u128 vf25 __asm__("vf25");
            boundsMin = vf26;
            boundsMax = vf25;
        }
    };

    // RotateRows, keeping v's w.
    static u128 RotateRowsKeepW(u128 r0, u128 r1, u128 r2, u128 v)
    {
        u128 out;
        __asm__("vmulax.xyz ACC, %1, %4x\n\tvmadday.xyz ACC, %2, %4y\n\tvmaddz.xyz %0, %3, %4z"
                : "=j"(out) : "j"(r0), "j"(r1), "j"(r2), "0"(v));
        return out;
    }

    static Vec RotateRowsKeepW(Vec r0, Vec r1, Vec r2, Vec v)
    {
        Vec r;
        r.q = RotateRowsKeepW(r0.q, r1.q, r2.q, v.q);
        return r;
    }
};

template <class M> inline u128 Vu0::RotateVecRows(const M& m, u128 v)
{
    const Vec* r = (const Vec*)&m;
    u128 out;
    __asm__("vmulax.xyz ACC, %1, %4x\n\tvmadday.xyz ACC, %2, %4y\n\tvmaddz.xyz %0, %3, %4z"
            : "=j"(out) : "j"(r[0].q), "j"(r[1].q), "j"(r[2].q), "0"(v));
    return out;
}

template <class M> inline u128 Vu0::RotateTransposedVecRows(const M& m, u128 v)
{
    const Vec* r = (const Vec*)&m;
    u128 out, p0, p1, p2, one;
    __asm__("vmul.xyzw %2, %5, %8\n\tvmaxw.xyzw %1, vf0, vf0w\n\tvmul.xyzw %3, %6, %8\n\tvmul.xyzw %4, %7, %8\n\t"
            "vadday.x ACC, %2, %2y\n\tvmaddz.x %0, %1, %2z\n\tvaddax.y ACC, %3, %3x\n\tvmaddz.y %0, %1, %3z\n\t"
            "vaddax.z ACC, %4, %4x\n\tvmaddy.z %0, %1, %4y"
            : "=&j"(out), "=&j"(one), "=&j"(p0), "=&j"(p1), "=&j"(p2)
            : "j"(r[0].q), "j"(r[1].q), "j"(r[2].q), "j"(v));
    return out;
}

inline Vu0::Rows Vu0::Transpose(const Rows& m) return y
{
    const u128* p = (const u128*)&m;
    u128 r0 = p[0], r1 = p[1], r2 = p[2];
    u128 lo01, hi01, lo2, hi2;
    __asm__("pextlw %0, %5, %4\n\tpextuw %1, %5, %4\n\tpextlw %2, $0, %6\n\tpextuw %3, $0, %6"
            : "=&r"(lo01), "=&r"(hi01), "=&r"(lo2), "=&r"(hi2) : "r"(r0), "r"(r1), "r"(r2));
    u128 c0, c1, c2;
    __asm__("pcpyld %0, %4, %3\n\tpcpyud %1, %3, %4\n\tpcpyld %2, %6, %5"
            : "=&r"(c0), "=&r"(c1), "=&r"(c2) : "r"(lo01), "r"(lo2), "r"(hi01), "r"(hi2));
    Rows t;
    t.r[0] = c0;
    y.r[0] = t.r[0];
    t.r[1] = c1;
    y.r[1] = t.r[1];
    t.r[2] = c2;
    y.r[2] = t.r[2];
}

#endif
