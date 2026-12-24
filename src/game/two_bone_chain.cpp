// SPDX-License-Identifier: CC0-1.0
// The solver of two-bone chains, which bends an arm or a leg so that its end reaches a point.
#include "common.h"
#include "object_motion.h"
#include "mul_rotation.h"
#include "vu0.h"
#include "placed_object.h"
#include "pose_source.h"
#include "fpu.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/arccosine.h"
#include "functions/global_tables.h"
#include "functions/two_bone_chain.h"
#include "math_constants.h"
#include "libm.h"
#include "normalize.h"

// Unused.
extern const f32 g_unusedChainLowestFloat0 = -F32_MAX;
extern const f32 g_unusedChainLowestFloat1 = -F32_MAX;

// The frames along a chain, from its end up.
enum ChainFrame {
    CHAIN_END = 0,      // only a position: the hand's or the ankle's
    CHAIN_LOWER = 1,    // the lower bone, from the elbow
    CHAIN_UPPER = 2,    // the upper bone, from the shoulder
    CHAIN_PARENT = 3,   // the upper bone's parent
    CHAIN_FRAME_COUNT = 4
};

// Pulls an object that is out of its chain's reach back to the chain's full length.
static inline void LimitChainReach(PlacedObject* self, LinkRecord* record)
{
    typedef Vu0::Vec Vec;
    f32 reach = Vu0::ToFpuFloat(Vu0::Length(Vec::Of(record->lowerSegment->pos)))
        + Vu0::ToFpuFloat(Vu0::Length(Vec::Of(record->chainTipOffset)));
    Vec4 to;
    Vec4 diff;
    Vu0::V(diff) = Vu0::Sub(Vec::Of(self->worldPos), Vec::Of(record->upperSegment->worldPos));
    f32 distance = Vu0::ToFpuFloat(Vu0::Length(Vec::Of(diff)));
    if (reach < distance) {
        Vu0::V(diff) = Vu0::MulX(Vec::Of(diff), Vec::Scalar(reach / distance));
        Vu0::V(to) = Vu0::Add(Vec::Of(record->upperSegment->worldPos), Vec::Of(diff));
        SetPlacedObjectVelocity(self, &g_zeroVector);
        TransformPointBetweenFrames(NULL, self->parent, &to, &to);
        self->descriptor()->setPosition(self, &to);
    }
}

// Returns the cosine of the elbow's angle at which the chain's end is at a distance from the shoulder.
static inline f32 GetElbowCosine(f32 distance, f32 upperLen, f32 lowerLen)
{
    f32 cosine = (distance * distance - upperLen * upperLen - lowerLen * lowerLen) / (2.0f * upperLen * lowerLen);
    if (cosine > 1.0f) {
        cosine = 1.0f;
    } else if (cosine < -1.0f) {
        cosine = -1.0f;
    }
    return cosine;
}

// Turns the lower bone of a chain back to its rest rotation.
static inline void RestLowerBone(PlacedObject* lowerBone)
{
    LinkRecord* lowerRecord = lowerBone->linkRecord;
    if (lowerRecord && (lowerRecord->flags & (LINK_INNER_ROTATION | LINK_OUTER_ROTATION))) {
        MulRotationInto(&lowerBone->rot, lowerRecord->outerRotation, lowerRecord->innerRotation);
    } else {
        CopyMat3(&lowerBone->rot, &g_identityMatrix);
    }
}

// Poses the chain of an arm or a leg, given in the link record of the hand or ankle: turns the upper bone at
// the shoulder and the lower one at the elbow so that the chain's end is at chainTarget. The elbow bends as
// the law of cosines has it for the distance; the whole chain is then swung toward the target and twisted
// about the line to it.
void SolveTwoBoneChain(PlacedObject* self)
{
    typedef Vu0::Vec Vec;
    LinkRecord* record = self->linkRecord;
    s32 flags = record->chainFlags;
    PlacedObject* upperBone = record->upperSegment;
    PlacedObject* lowerBone = record->lowerSegment;
    PlacedObject* top = record->chainTop;
    if (flags & LINK_CHAIN_LIMIT_REACH) {
        LimitChainReach(self, record);
    }
    // Start from the bones' rest rotations
    upperBone->rot = MulRotationDirect(upperBone->linkRecord->outerRotation, upperBone->linkRecord->innerRotation);
    RestLowerBone(lowerBone);
    RecomputeObjectFrame(upperBone);
    // The target, the end of the chain and the frames of its bones, all in top's frame
    Vec4 target = record->chainTarget;
    Vec4 vel = g_zeroVector;
    TransformStateToAncestorFrame(self, top, &target, NULL, &vel, NULL);
    Vec4 pos[CHAIN_FRAME_COUNT];
    Mat3 rot[CHAIN_FRAME_COUNT];
    Vec4 vels[CHAIN_FRAME_COUNT];
    Vec4 spins[CHAIN_FRAME_COUNT];
    AccumulateFrameChain(lowerBone, top, CHAIN_FRAME_COUNT - CHAIN_LOWER, &pos[CHAIN_LOWER], &rot[CHAIN_LOWER],
                         &vels[CHAIN_LOWER], &spins[CHAIN_LOWER]);
    Vu0::V(pos[CHAIN_END]) = Vu0::Rotate(rot[CHAIN_LOWER], Vec::Of(record->chainTipOffset));
    Vu0::V(pos[CHAIN_END]) = Vu0::Add(Vec::Of(pos[CHAIN_END]), Vec::Of(pos[CHAIN_LOWER]));
    // Bend the elbow until the end is as far from the shoulder as the target
    Vec4 upperSeg;
    Vu0::V(upperSeg) = Vu0::Sub(Vec::Of(pos[CHAIN_LOWER]), Vec::Of(pos[CHAIN_UPPER]));
    Vec4 lowerSeg;
    Vu0::V(lowerSeg) = Vu0::Sub(Vec::Of(pos[CHAIN_END]), Vec::Of(pos[CHAIN_LOWER]));
    Vec4 toTarget;
    Vu0::V(toTarget) = Vu0::Sub(Vec::Of(target), Vec::Of(pos[CHAIN_UPPER]));
    f32 upperLen = Vu0::ToFloat(Vu0::Length(Vec::Of(upperSeg)));
    f32 lowerLen = Vu0::ToFpuFloat(Vu0::Length(Vec::Of(lowerSeg)));
    f32 targetLen = Vu0::ToFpuFloat(Vu0::Length(Vec::Of(toTarget)));
    Vec4 axis;
    f32 angle = ComputeAngleBetweenVectors(&upperSeg, &lowerSeg, &axis);
    f32 cosine = GetElbowCosine(targetLen, upperLen, lowerLen);
    Mat3 bend;
    BuildAxisAngleMatrix(&axis, Arccosine(cosine) - angle, &bend);
    Vec4 bent;
    Vec4 reachVec;
    Vu0::V(bent) = Vu0::Rotate(bend, Vec::Of(lowerSeg));
    lowerSeg = bent;
    Vu0::V(reachVec) = Vu0::Add(Vec::Of(upperSeg), Vec::Of(bent));
    // Swing the bent chain onto the target and twist it by the record's angle
    Mat3 swing;
    BuildRotationBetweenVectors(&reachVec, &toTarget, &swing);
    Mat3 twist;
    Vec4 dir = toTarget;
    Vu0::V(dir) = Vu0::Normalize(Vec::Of(dir));
    BuildAxisAngleMatrix(&dir, self->linkRecord->chainTwist, &twist);
    Mat3 twistSwing;
    twistSwing = MulRotation(twist, swing);
    swing = twistSwing;
    // Back into each bone's parent frame
    Mat3 upper;
    Mat3 lower;
    lower = MulRotation(bend, rot[CHAIN_LOWER]);
    lowerBone->rot = ComputeRotationInFrame(rot[CHAIN_UPPER], lower);
    upper = MulRotation(swing, rot[CHAIN_UPPER]);
    upperBone->rot = ComputeRotationInFrame(rot[CHAIN_PARENT], upper);
    RecomputeObjectFrame(upperBone);
    // The spins that follow the target's motion: the elbow's from the speed the target moves away at, the
    // shoulder's from the rest of its motion and the twist. The elbow's angle t has
    // cos(t) = (L^2 - a^2 - b^2) / (2ab), so dt = -L dL / (ab sin t)
    if (flags & LINK_CHAIN_FOLLOW_VELOCITY) {
        Vec4 relVel;
        Vu0::V(relVel) = Vu0::Sub(Vec::Of(vel), Vec::Of(vels[CHAIN_UPPER]));
        f32 rate;
        if (AreFloatsNearlyEqual(fabsf(cosine), 1.0f, 1e-4f)) {
            rate = 0.0f;
        } else {
            f32 scale = targetLen / (lowerLen * upperLen);
            f32 extensionSpeed = Vu0::ToFloat(Vu0::Dot(Vec::Of(relVel), Vec::Of(dir)));
            rate = -1.0f / Fpu::Sqrt(1.0f - cosine * cosine) * scale * extensionSpeed;
        }
        Vec4 spin;
        Vu0::V(spin) = Vu0::MulX(Vec::Of(axis), Vec::Scalar(rate));
        Vec4 sweptLower;
        Vec4 sweep;
        Vec4 rest;
        Vec4 swingAxis;
        Vec4 swingSpin;
        Vec4 total;
        Vec4 twistSpin;
        Vec4 bendSpin;
        Vec4 rel;
        Vu0::V(sweptLower) = Vu0::Rotate(swing, Vec::Of(lowerSeg));
        Vu0::V(bendSpin) = Vu0::RotateXyz(swing, Vec::Of(spin));
        Vu0::V(sweep) = Vu0::Cross(Vec::Of(bendSpin), Vec::Of(sweptLower));
        Vu0::V(rest) = Vu0::Sub(Vec::Of(relVel), Vec::Of(sweep));
        f32 restLen = Vu0::ToFpuFloat(Vu0::Length(Vec::Of(rest)));
        Vu0::V(swingAxis) = Vu0::Cross(Vec::Of(toTarget), Vec::Of(rest));
        NormalizeVector(swingAxis, g_unitXVector);
        Vu0::V(swingSpin) = Vu0::MulX(Vec::Of(swingAxis), Vec::Scalar(restLen / targetLen));
        Vu0::V(twistSpin) = Vu0::MulX(Vec::Of(dir), Vec::LoadScalar(self->linkRecord->chainTwistRate));
        Vu0::V(total) = Vu0::Add(Vec::Of(twistSpin), Vec::Of(swingSpin));
        Vu0::V(rel) = Vu0::Sub(Vec::Of(total), Vec::Of(spins[CHAIN_PARENT]));
        Vu0::V(lowerBone->spin) = Vu0::RotateTransposed(rot[CHAIN_UPPER], Vec::Of(spin));
        Vu0::V(upperBone->spin) = Vu0::RotateTransposed(rot[CHAIN_PARENT], Vec::Of(rel));
    } else {
        lowerBone->spin = g_zeroVector;
        upperBone->spin = g_zeroVector;
    }
    lowerBone->linkRecord->chainDirty = 0;
    upperBone->linkRecord->chainDirty = 0;
}
