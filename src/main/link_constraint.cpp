// SPDX-License-Identifier: CC0-1.0
// From 0x16C470 to 0x16CE00. Its name is ours, after ApplyLinkConstraint, nearly all of its code
// (0x8D4 of 0x990 bytes); the small overrides before it are described below.
#include "common.h"
#include "attack_kind.h"
#include "transform_object.h"
#include "asm_functions.h"
#include "draw_forwarding_object.h"
#include "vu0.h"
#include "placed_object.h"
#include "attachment.h"
#include "fpu.h"
#include "asm_func.h"
#include "draw_forwarding_collider.h"
#include "globals.h"
#include "functions/aim_spot.h"
#include "functions/collider.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/warp_menu.h"

// Small overrides of three classes (0x76's set-up and transform read, the slot 0xA4 of 0x35 and
// of 0x52) and ApplyLinkConstraint, a two-bone IK solver on VU0. Its .rodata is
// InitHookSpot's FLT_MAX literal at 0x24A7DC and, after it, two -FLT_MAX words no code reads.

extern "C" f32 Arccosine(f32 x);

// Initialiser of class 0x76, the hook: the aim spot's, answering only to the cane's reach, with
// its grab and release sounds and no height limit.
void InitHookSpot(void* object)
{
    HookSpot* self = (HookSpot*)object;
    InitAimSpot(object);
    self->attackMask = ATTACK_KIND_HOOK;
    self->grabSound = 8;
    self->releaseSound = 9;
    self->maxHeightAbove = 3.4028234663852886e+38f;
}

// Two words no code reads, after InitHookSpot's literal: those of functions the linker stripped
// (func_0016C4D8 is what it left of one). The zeros after them are the linker's padding before
// target_follower's 16-aligned .rodata.
extern const f32 D_0024A7E0 = -3.40282347e+38f;
extern const f32 D_0024A7E4 = -3.40282347e+38f;

// A hook spot's load: a transform object's.
void LoadHookSpot(TransformObject* self, void* stream)
{
    ReadTransformObject(self, stream);
}

LINKER_REMNANT(func_0016C4D8);

// Class 0x35's draw: the collider's.
void ForwardColliderDraw(DrawForwardingCollider* self, void* camera, void* quads)
{
    DrawCollider(self, camera, quads);
}

// Class 0x52's draw: the placed object's.
void ForwardPlacedObjectDraw(DrawForwardingObject* self, void* camera, void* quads)
{
    DrawPlacedObject(self, camera, quads);
}

// vec made unit length, or fallback when shorter than 0.0001.
static inline void NormalizeVector(Vec4& vec, const Vec4& fallback)
{
    u128 len = Vu0::Length(Vu0::Q(vec));
    if (Vu0::ToFloatMoved(len) < 0.0001f) {
        vec = fallback;
    } else {
        *(Vu0::Vec*)&vec = Vu0::DivX(Vu0::Vec::Of(vec), Vu0::Vec::Of(len));
    }
}

// The product outer inner of two rotations, returned: inner's rows each rotated by outer.
static inline Mat3 MulRotationValue(const Mat3& outer, const Mat3& inner) return product
{
    const u128* outerRows = (const u128*)&outer;
    u128 row0 = outerRows[0];
    u128 row1 = outerRows[1];
    u128 row2 = outerRows[2];
    const u128* innerRows = (const u128*)&inner;
    Vec4 copy0;
    Vec4 copy1;
    Vec4 copy2;
    Vu0::Q(copy0) = *(u128*)&product.r[0] = Vu0::RotateRows(row0, row1, row2, innerRows[0]);
    Vu0::Q(copy1) = *(u128*)&product.r[1] = Vu0::RotateRows(row0, row1, row2, innerRows[1]);
    Vu0::Q(copy2) = *(u128*)&product.r[2] = Vu0::RotateRows(row0, row1, row2, innerRows[2]);
}

// The same with inner's rows read through Vu0::Q, which CSE folds into frame offsets.
static inline Mat3 MulRotationQ(const Mat3& outer, const Mat3& inner)
{
    const u128* outerRows = (const u128*)&outer;
    u128 row0 = outerRows[0];
    u128 row1 = outerRows[1];
    u128 row2 = outerRows[2];
    Vec4 copy0;
    Vec4 copy1;
    Vec4 copy2;
    Mat3 product;
    Vu0::Q(copy0) = *(u128*)&product.r[0] = Vu0::RotateRows(row0, row1, row2, Vu0::Q(inner.r[0]));
    Vu0::Q(copy1) = *(u128*)&product.r[1] = Vu0::RotateRows(row0, row1, row2, Vu0::Q(inner.r[1]));
    Vu0::Q(copy2) = *(u128*)&product.r[2] = Vu0::RotateRows(row0, row1, row2, Vu0::Q(inner.r[2]));
    return product;
}

// MulRotationQ with g++'s named return value.
static inline Mat3 MulRotationQNamed(const Mat3& outer, const Mat3& inner) return product
{
    const u128* outerRows = (const u128*)&outer;
    u128 row0 = outerRows[0];
    u128 row1 = outerRows[1];
    u128 row2 = outerRows[2];
    Vec4 copy0;
    Vec4 copy1;
    Vec4 copy2;
    Vu0::Q(copy0) = *(u128*)&product.r[0] = Vu0::RotateRows(row0, row1, row2, Vu0::Q(inner.r[0]));
    Vu0::Q(copy1) = *(u128*)&product.r[1] = Vu0::RotateRows(row0, row1, row2, Vu0::Q(inner.r[1]));
    Vu0::Q(copy2) = *(u128*)&product.r[2] = Vu0::RotateRows(row0, row1, row2, Vu0::Q(inner.r[2]));
}

// The product outer inner of two rotations into out: inner's rows each rotated by outer's rows, loaded once,
// each result row stored to the matrix local and then to its vector local, then the matrix
// copied out (mul_rotation.h's MulRotationRowsX, the locals written by address rather than
// through Vu0::Q, whose reference pseudo CSE would share with a later use of the same frame
// address).
static inline void MulRotationInto(Mat3* out, const Mat3& outer, const Mat3& inner)
{
    const u128* outerRows = (const u128*)&outer;
    u128 row0 = outerRows[0];
    u128 row1 = outerRows[1];
    u128 row2 = outerRows[2];
    Vec4 copy0;
    Vec4 copy1;
    Vec4 copy2;
    Mat3 product;
    *(u128*)&copy0 = *(u128*)&product.r[0] = Vu0::RotateRows(row0, row1, row2, Vu0::Q(inner.r[0]));
    *(u128*)&copy1 = *(u128*)&product.r[1] = Vu0::RotateRows(row0, row1, row2, Vu0::Q(inner.r[1]));
    *(u128*)&copy2 = *(u128*)&product.r[2] = Vu0::RotateRows(row0, row1, row2, Vu0::Q(inner.r[2]));
    *out = product;
}

// Poses a two-segment chain (upperBone above lowerBone, under top) so its end reaches the target stored in the
// link record: two-bone inverse kinematics, the bend from the law of cosines on the segment
// lengths, then a swing toward the target and a twist about it. Flag 2 first pulls self in when
// out of reach; flag 1 also sets the spins from the target's velocity.
void ApplyLinkConstraint(PlacedObject* self)
{
    typedef Vu0::Vec Vec;
    LinkRecord* rec = self->linkRecord;
    s32 flags = rec->linkFlags;
    PlacedObject* upperBone = (PlacedObject*)rec->linkParent;
    PlacedObject* lowerBone = (PlacedObject*)rec->chainEnd;
    PlacedObject* top = (PlacedObject*)rec->chainTop;
    // Out of reach: pull the end back to the chain's full length from the upper bone.
    if (flags & 2) {
        f32 reach = Vu0::ToFloatMoved(Vu0::Length(Vec::Of(lowerBone->pos))) + Vu0::ToFloatMoved(Vu0::Length(Vec::Of(rec->quads[1])));
        Vec4 to;
        Vec4 diff;
        *(Vec*)&diff = Vu0::Sub(Vec::Of(self->worldPos), Vec::Of(upperBone->worldPos));
        f32 distance = Vu0::ToFloatMoved(Vu0::Length(Vec::Of(diff)));
        if (reach < distance) {
            *(Vec*)&diff = Vu0::MulX(Vec::Of(diff), Vec::Scalar(reach / distance));
            *(Vec*)&to = Vu0::Add(Vec::Of(((PlacedObject*)rec->linkParent)->worldPos), Vec::Of(diff));
            SetPlacedObjectVelocity(self, (Vec4*)&g_zeroVector);
            TransformPointBetweenFrames(0, (PlacedObject*)self->parent, &to, &to);
            self->desc02()->setPosition(self, &to);
        }
    }
    // Start from the bones' rest rotations.
    upperBone->rot = MulRotationValue(upperBone->linkRecord->m[1], upperBone->linkRecord->m[0]);
    LinkRecord* rb = lowerBone->linkRecord;
    if (rb != 0 && (rb->flags & 3)) {
        lowerBone->rot = MulRotationValue(rb->m[1], rb->m[0]);
    } else {
        Mat3* lowerRot = &lowerBone->rot;
        *lowerRot = g_identityMatrix;
    }
    if (upperBone->desc->recomputeFrame != 0) {
        upperBone->desc->recomputeFrame(upperBone);
    }
    // The target and the joints (end, elbow, shoulder) in the top's frame.
    Vec4 target = *(Vec4*)&rec->quads[0];
    Vec4 vel = g_zeroVector;
    TransformStateToAncestorFrame(self, top, &target, 0, &vel, 0);
    Vec4 pos[4];
    Mat3 rot[4];
    Vec4 vels[4];
    Vec4 spins[4];
    AccumulateFrameChain(lowerBone, top, 3, &pos[1], &rot[1], &vels[1], &spins[1]);
    *(Vec*)&pos[0] = Vu0::Rotate(rot[1], Vec::Of(rec->quads[1]));
    *(Vec*)&pos[0] = Vu0::Add(Vec::Of(pos[0]), Vec::Of(pos[1]));
    Vec4 upperSeg;
    Vec4 lowerSeg;
    Vec4 toTarget;
    // Bend the elbow so the shoulder-to-end distance equals the distance to the target.
    *(Vec*)&upperSeg = Vu0::Sub(Vec::Of(pos[1]), Vec::Of(pos[2]));
    *(Vec*)&lowerSeg = Vu0::Sub(Vec::Of(pos[0]), Vec::Of(pos[1]));
    *(Vec*)&toTarget = Vu0::Sub(Vec::Of(target), Vec::Of(pos[2]));
    f32 upperLen = Vu0::ToFloatMoved(Vu0::Length(Vec::Of(upperSeg)));
    f32 lowerLen = Vu0::ToFloatMoved(Vu0::Length(Vec::Of(lowerSeg)));
    f32 targetLen = Vu0::ToFloatMoved(Vu0::Length(Vec::Of(toTarget)));
    Vec4 axis;
    f32 angle = ComputeAngleBetweenVectors(&upperSeg, &lowerSeg, &axis);
    f32 cosine = (targetLen * targetLen - upperLen * upperLen - lowerLen * lowerLen) / (2.0f * upperLen * lowerLen);
    if (1.0f < cosine) {
        cosine = 1.0f;
    } else if (cosine < -1.0f) {
        cosine = -1.0f;
    }
    Mat3 bend;
    f32 turn = Arccosine(cosine) - angle;
    BuildAxisAngleMatrix(&axis, turn, &bend);
    Vec4 bent;
    Vec4 reachVec;
    *(Vec*)&lowerSeg = *(Vec*)&bent = Vu0::Rotate(bend, Vec::Of(lowerSeg));
    *(Vec*)&reachVec = Vu0::Add(Vec::Of(upperSeg), Vec::Of(bent));
    // Swing the bent chain onto the target, twisted about it by the record's angle.
    Mat3 swing;
    BuildRotationBetweenVectors(&reachVec, &toTarget, (f32*)&swing);
    Mat3 twist;
    Vec4 dir;
    dir = toTarget;
    *(Vec*)&dir = Vu0::DivX(Vec::Of(toTarget), Vu0::Length(Vec::Of(toTarget)));
    BuildAxisAngleMatrix(&dir, self->linkRecord->angle, &twist);
    Mat3 twistSwing;
    MulRotationInto(&twistSwing, twist, swing);
    swing = twistSwing;
    // Back into each bone's parent frame.
    Mat3 upper;
    Mat3 lower;
    MulRotationInto(&lower, bend, rot[1]);
    lowerBone->rot = MultiplyByTransposedMatrix3x3(rot[2], lower);
    MulRotationInto(&upper, swing, rot[2]);
    upperBone->rot = MultiplyByTransposedMatrix3x3(rot[3], upper);
    if (upperBone->desc->recomputeFrame != 0) {
        upperBone->desc->recomputeFrame(upperBone);
    }
    // Flag 1: spins that follow the target's motion (elbow rate from the closing speed, the
    // rest of the motion as a swing, plus the twist's rate).
    if (flags & 1) {
        Vec4 relVel;
        Vec4 spin;
        Vec4 work;
        Vec4 sweep;
        Vec4 rest;
        Vec4 swingAxis;
        Vec4 swingSpin;
        Vec4 total;
        Vec4 twistSpin;
        Vec4 bendSpin;
        Vec4 rel;
        *(Vec*)&relVel = Vu0::Sub(Vec::Of(vel), Vec::Of(vels[2]));
        f32 rate;
        if (AreFloatsNearlyEqual(__builtin_fabsf(cosine), 1.0f, 1e-4f)) {
            rate = 0.0f;
        } else {
            f32 scale = targetLen / (lowerLen * upperLen);
            f32 closingSpeed = Vu0::ToFloat(Vu0::Dot(Vec::Of(relVel), Vec::Of(dir)));
            rate = -1.0f / Fpu::Sqrt(1.0f - cosine * cosine) * scale * closingSpeed;
        }
        *(Vec*)&work = Vec::FromFloat(rate);
        *(Vec*)&spin = Vu0::MulX(Vec::Of(axis), Vec::Of(work));
        *(Vec*)&work = Vu0::Rotate(swing, Vec::Of(lowerSeg));
        *(Vec*)&bendSpin = Vu0::RotateUntied(swing, Vec::Of(spin));
        *(Vec*)&sweep = Vu0::Cross(Vec::Of(bendSpin), Vec::Of(work));
        *(Vec*)&rest = Vu0::Sub(Vec::Of(relVel), Vec::Of(sweep));
        f32 restLen = Vu0::ToFloatMoved(Vu0::Length(Vec::Of(rest)));
        *(Vec*)&swingAxis = Vu0::Cross(Vec::Of(toTarget), Vec::Of(rest));
        NormalizeVector(swingAxis, g_unitXVector);
        *(Vec*)&swingSpin = Vu0::MulX(Vec::Of(swingAxis), Vec::Scalar(restLen / targetLen));
        *(Vec*)&twistSpin = Vu0::MulX(Vec::Of(dir), Vec::ScalarAtValue(self->linkRecord->angleSlope));
        *(Vec*)&total = Vu0::Add(Vec::Of(twistSpin), Vec::Of(swingSpin));
        *(Vec*)&rel = Vu0::Sub(Vec::Of(total), Vec::Of(spins[3]));
        *(Vec*)&lowerBone->angularVelocity = Vu0::RotateTransposed(rot[2], Vec::Of(spin));
        *(Vec*)&upperBone->angularVelocity = Vu0::RotateTransposed(rot[3], Vec::Of(rel));
    } else {
        lowerBone->angularVelocity = g_zeroVector;
        upperBone->angularVelocity = g_zeroVector;
    }
    lowerBone->linkRecord->second = 0;
    upperBone->linkRecord->second = 0;
}
