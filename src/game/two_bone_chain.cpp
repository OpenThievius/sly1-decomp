// SPDX-License-Identifier: CC0-1.0
// The solver of two-bone chains, which bends an arm or a leg so that its end reaches a point, and the few
// methods of the hook spot and of two classes that only draw.
#include "common.h"
#include "mul_rotation.h"
#include "attack_kind.h"
#include "transform_object.h"
#include "draw_forwarding_object.h"
#include "vu0.h"
#include "placed_object.h"
#include "attachment.h"
#include "fpu.h"
#include "draw_forwarding_collider.h"
#include "functions/aim_spot.h"
#include "functions/collider.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/arccosine.h"
#include "functions/global_tables.h"
#include "functions/oscillator.h"
#include "functions/two_bone_chain.h"
#include "math_constants.h"
#include "libm.h"
#include "sound_effect_id.h"

// A hook answers only to the cane's reach, from any height.
void InitHookSpot(HookSpot* self)
{
    InitAimSpot(self);
    self->attackMask = ATTACK_KIND_HOOK;
    self->grabSound = SOUND_EFFECT_GRAB;
    self->releaseSound = SOUND_EFFECT_RELEASE;
    self->maxHeightAbove = F32_MAX;
}

// Unused.
extern const f32 g_unusedChainLimitLow = -F32_MAX;
extern const f32 g_unusedChainLimitHigh = -F32_MAX;

void LoadHookSpot(TransformObject* self, BufferedStream* stream)
{
    ReadTransformObject(self, stream);
}

void ForwardColliderDraw(DrawForwardingCollider* self, Camera* camera, ScaledTransform* transform)
{
    DrawCollider(self, camera, transform);
}

void ForwardPlacedObjectDraw(DrawForwardingObject* self, Camera* camera, ScaledTransform* transform)
{
    DrawPlacedObject(self, camera, transform);
}

// Makes vec unit length, or fallback if it has no length.
static inline void NormalizeVector(Vec4& vec, const Vec4& fallback)
{
    u128 len = Vu0::Length(Vu0::Q(vec));
    if (Vu0::ToFloatFromGpr(len) < 0.0001f) {
        vec = fallback;
    } else {
        Vu0::Q(vec) = Vu0::DivX(Vu0::Vec::Of(vec), Vu0::Vec::Of(len)).q;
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
    // Pull a hand that is out of reach back to the arm's full length
    if (flags & LINK_CHAIN_LIMIT_REACH) {
        f32 reach = Vu0::ToFloatFromGpr(Vu0::Length(Vec::Of(lowerBone->pos))) + Vu0::ToFloatFromGpr(Vu0::Length(Vec::Of(record->chainTipOffset)));
        Vec4 to;
        Vec4 diff;
        Vu0::Q(diff) = Vu0::Sub(Vec::Of(self->worldPos), Vec::Of(upperBone->worldPos)).q;
        f32 distance = Vu0::ToFloatFromGpr(Vu0::Length(Vec::Of(diff)));
        if (reach < distance) {
            Vu0::Q(diff) = Vu0::MulX(Vec::Of(diff), Vec::Scalar(reach / distance)).q;
            Vu0::Q(to) = Vu0::Add(Vec::Of(record->upperSegment->worldPos), Vec::Of(diff)).q;
            SetPlacedObjectVelocity(self, &g_zeroVector);
            TransformPointBetweenFrames(NULL, self->parent, &to, &to);
            self->descriptor()->setPosition(self, &to);
        }
    }
    // Start from the bones' rest rotations
    upperBone->rot = MulRotationValue(upperBone->linkRecord->outerRotation, upperBone->linkRecord->innerRotation);
    LinkRecord* lowerRecord = lowerBone->linkRecord;
    if (lowerRecord && (lowerRecord->flags & (LINK_INNER_ROTATION | LINK_OUTER_ROTATION))) {
        MulRotationCopied(&lowerBone->rot, lowerRecord->outerRotation, lowerRecord->innerRotation);
    } else {
        Mat3* lowerRot = &lowerBone->rot;
        *lowerRot = g_identityMatrix;
    }
    if (upperBone->desc->recomputeFrame) {
        upperBone->desc->recomputeFrame(upperBone);
    }
    // The target, and the end, the elbow and the shoulder (pos[0] to pos[2]) in top's frame
    Vec4 target = record->chainTarget;
    Vec4 vel = g_zeroVector;
    TransformStateToAncestorFrame(self, top, &target, NULL, &vel, NULL);
    Vec4 pos[4];
    Mat3 rot[4];
    Vec4 vels[4];
    Vec4 spins[4];
    AccumulateFrameChain(lowerBone, top, 3, &pos[1], &rot[1], &vels[1], &spins[1]);
    Vu0::Q(pos[0]) = Vu0::Rotate(rot[1], Vec::Of(record->chainTipOffset)).q;
    Vu0::Q(pos[0]) = Vu0::Add(Vec::Of(pos[0]), Vec::Of(pos[1])).q;
    Vec4 upperSeg;
    Vec4 lowerSeg;
    Vec4 toTarget;
    // Bend the elbow until the end is as far from the shoulder as the target
    Vu0::Q(upperSeg) = Vu0::Sub(Vec::Of(pos[1]), Vec::Of(pos[2])).q;
    Vu0::Q(lowerSeg) = Vu0::Sub(Vec::Of(pos[0]), Vec::Of(pos[1])).q;
    Vu0::Q(toTarget) = Vu0::Sub(Vec::Of(target), Vec::Of(pos[2])).q;
    f32 upperLen = Vu0::ToFloat(Vu0::Length(Vec::Of(upperSeg)));
    f32 lowerLen = Vu0::ToFloatFromGpr(Vu0::Length(Vec::Of(lowerSeg)));
    f32 targetLen = Vu0::ToFloatFromGpr(Vu0::Length(Vec::Of(toTarget)));
    Vec4 axis;
    f32 angle = ComputeAngleBetweenVectors(&upperSeg, &lowerSeg, &axis);
    f32 cosine = (targetLen * targetLen - upperLen * upperLen - lowerLen * lowerLen) / (2.0f * upperLen * lowerLen);
    if (cosine > 1.0f) {
        cosine = 1.0f;
    } else if (cosine < -1.0f) {
        cosine = -1.0f;
    }
    Mat3 bend;
    f32 turn = Arccosine(cosine) - angle;
    BuildAxisAngleMatrix(&axis, turn, &bend);
    Vec4 bent;
    Vec4 reachVec;
    Vu0::Q(lowerSeg) = Vu0::Q(bent) = Vu0::Rotate(bend, Vec::Of(lowerSeg)).q;
    Vu0::Q(reachVec) = Vu0::Add(Vec::Of(upperSeg), Vec::Of(bent)).q;
    // Swing the bent chain onto the target and twist it by the record's angle
    Mat3 swing;
    BuildRotationBetweenVectors(&reachVec, &toTarget, &swing);
    Mat3 twist;
    Vec4 dir = toTarget;
    Vu0::Q(dir) = Vu0::DivX(Vec::Of(toTarget), Vu0::Length(Vec::Of(toTarget))).q;
    BuildAxisAngleMatrix(&dir, self->linkRecord->chainTwist, &twist);
    Mat3 twistSwing;
    MulRotation(&twistSwing, twist, swing);
    swing = twistSwing;
    // Back into each bone's parent frame
    Mat3 upper;
    Mat3 lower;
    MulRotation(&lower, bend, rot[1]);
    lowerBone->rot = MultiplyByTransposedMatrix3x3(rot[2], lower);
    MulRotation(&upper, swing, rot[2]);
    upperBone->rot = MultiplyByTransposedMatrix3x3(rot[3], upper);
    if (upperBone->desc->recomputeFrame) {
        upperBone->desc->recomputeFrame(upperBone);
    }
    // The spins that follow the target's motion: the elbow's from the speed the target comes closer at, the
    // shoulder's from the rest of its motion and the twist. The elbow's angle t has
    // cos(t) = (L^2 - a^2 - b^2) / (2ab), so dt = -L dL / (ab sin t)
    if (flags & LINK_CHAIN_FOLLOW_VELOCITY) {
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
        Vu0::Q(relVel) = Vu0::Sub(Vec::Of(vel), Vec::Of(vels[2])).q;
        f32 rate;
        if (AreFloatsNearlyEqual(fabsf(cosine), 1.0f, 1e-4f)) {
            rate = 0.0f;
        } else {
            f32 scale = targetLen / (lowerLen * upperLen);
            f32 closingSpeed = Vu0::ToFloat(Vu0::Dot(Vec::Of(relVel), Vec::Of(dir)));
            rate = -1.0f / Fpu::Sqrt(1.0f - cosine * cosine) * scale * closingSpeed;
        }
        Vu0::Q(work) = Vec::FromFloat(rate).q;
        Vu0::Q(spin) = Vu0::MulX(Vec::Of(axis), Vec::Of(work)).q;
        Vu0::Q(work) = Vu0::Rotate(swing, Vec::Of(lowerSeg)).q;
        Vu0::Q(bendSpin) = Vu0::RotateXyz(swing, Vec::Of(spin)).q;
        Vu0::Q(sweep) = Vu0::Cross(Vec::Of(bendSpin), Vec::Of(work)).q;
        Vu0::Q(rest) = Vu0::Sub(Vec::Of(relVel), Vec::Of(sweep)).q;
        f32 restLen = Vu0::ToFloatFromGpr(Vu0::Length(Vec::Of(rest)));
        Vu0::Q(swingAxis) = Vu0::Cross(Vec::Of(toTarget), Vec::Of(rest)).q;
        NormalizeVector(swingAxis, g_unitXVector);
        Vu0::Q(swingSpin) = Vu0::MulX(Vec::Of(swingAxis), Vec::Scalar(restLen / targetLen)).q;
        Vu0::Q(twistSpin) = Vu0::MulX(Vec::Of(dir), Vec::ScalarAtValue(self->linkRecord->chainTwistRate)).q;
        Vu0::Q(total) = Vu0::Add(Vec::Of(twistSpin), Vec::Of(swingSpin)).q;
        Vu0::Q(rel) = Vu0::Sub(Vec::Of(total), Vec::Of(spins[3])).q;
        Vu0::Q(lowerBone->angularVelocity) = Vu0::RotateTransposed(rot[2], Vec::Of(spin)).q;
        Vu0::Q(upperBone->angularVelocity) = Vu0::RotateTransposed(rot[3], Vec::Of(rel)).q;
    } else {
        lowerBone->angularVelocity = g_zeroVector;
        upperBone->angularVelocity = g_zeroVector;
    }
    lowerBone->linkRecord->chainDirty = 0;
    upperBone->linkRecord->chainDirty = 0;
}
