// SPDX-License-Identifier: CC0-1.0
// Sly's locomotion blends. A gait blend (GaitClip) mixes walks and runs on level ground, up and
// down slopes, its clips lined up foot by foot; a strafe blend (StrafeClip) mixes steps in the
// eight directions of the wall sneaks and the strafing walk. Both set the character's
// headingVelocity, the ground's motion under his feet: the opposite of the way he moves.
#include "common.h"
#include "controllable.h"
#include "pose_source.h"
#include "aim_blend_grid.h"
#include "placed_object.h"
#include "vu0.h"
#include "functions/blend_animation.h"
#include "functions/heap.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/collider_span.h"
#include "functions/placed_object.h"
#include "scalar_math.h"
#include "varargs.h"
#include "functions/player_blend.h"

s32 g_leftFootStepMarkers[] = {GAIT_MARKER_LEFT_FOOT_DOWN, GAIT_MARKER_LEFT_FOOT_UP};
s32 g_rightFootStepMarkers[] = {GAIT_MARKER_RIGHT_FOOT_DOWN, GAIT_MARKER_RIGHT_FOOT_UP};
// The two key sequences of a gait blend, the left foot's and the right's (GAIT_SEQUENCE_COUNT).
s32 g_gaitRangeCounts[] = {FOOT_PHASE_COUNT, FOOT_PHASE_COUNT};
s32 g_gaitRangeOffsets[] = {offsetof(GaitClip, leftFoot), offsetof(GaitClip, rightFoot)};

enum GaitSequence { GAIT_SEQUENCE_LEFT_FOOT, GAIT_SEQUENCE_RIGHT_FOOT, GAIT_SEQUENCE_COUNT };

// The ids of each foot's bones: the foot tip, the ankle and the toes.
#define LEFT_FOOT_BONE_FIRST_ID 0x37
#define LEFT_FOOT_BONE_LAST_ID 0x39
#define RIGHT_FOOT_BONE_FIRST_ID 0x3A
#define RIGHT_FOOT_BONE_LAST_ID 0x3C

// Builds the blend of a gait's clips, or none when the level-ground slow clip is missing: reads
// each clip's step times from its markers, its motion and where its feet come down, then has each
// foot's bones timed by that foot's steps.
void CreateGaitBlend(Character* self, GaitClip* clips, BlendAnimation** out)
{
    Vec4 startPos;
    Vec4 endPos;
    BlendAnimation* blend;

    if (!clips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_SLOW)].anim) {
        *out = NULL;
        return;
    }
    clips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_SLOW)].weight = 1.0f;
    FillBlendItemKeyRanges(sizeof(GaitClip), GAIT_CLIP_COUNT, clips, offsetof(GaitClip, leftFoot), FOOT_PHASE_COUNT, g_leftFootStepMarkers);
    FillBlendItemKeyRanges(sizeof(GaitClip), GAIT_CLIP_COUNT, clips, offsetof(GaitClip, rightFoot), FOOT_PHASE_COUNT, g_rightFootStepMarkers);
    for (s32 i = 0; i < GAIT_CLIP_COUNT; i++) {
        GaitClip* clip = &clips[i];
        Animation* anim = clip->anim;
        if (anim) {
            PositionCurve* curve = anim->rootMotionTrack->pos;
            curve->vt->evaluate(curve, self, 0.0f, 1.0f, 0, &startPos, NULL);
            curve = anim->rootMotionTrack->pos;
            curve->vt->evaluate(curve, self, anim->length, 1.0f, 0, &endPos, NULL);
            Vu0::Q(clip->velocity) = Vu0::DivX(Vu0::Sub(Vu0::Vec::Of(startPos), Vu0::Vec::Of(endPos)),
                                               Vu0::Vec::LoadScalar(anim->length)).q;
            Vec4 leftPos;
            curve = FindAnimationTrackForObject(clip->anim, self->leftFoot)->pos;
            curve->vt->evaluate(curve, self->leftFoot, clip->leftFoot[FOOT_PHASE_PLANTED].start, 1.0f, 0, &leftPos, NULL);
            Vec4 rightPos;
            curve = FindAnimationTrackForObject(clip->anim, self->rightFoot)->pos;
            curve->vt->evaluate(curve, self->rightFoot, clip->rightFoot[FOOT_PHASE_PLANTED].start, 1.0f, 0, &rightPos, NULL);
            Vu0::Vec half = Vu0::Vec::Scalar(0.5f);
            Vu0::Q(clip->footMidpoint) = Vu0::MulXSum(Vu0::Vec::Of(leftPos), half, Vu0::Vec::Of(rightPos), half).q;
        }
    }
    BuildCombinedBlendAnimation(self, sizeof(GaitClip), GAIT_CLIP_COUNT, clips, GAIT_SEQUENCE_COUNT,
                                g_gaitRangeOffsets, g_gaitRangeCounts, &blend);
    // The tracks start out on the left foot's sequence.
    for (s32 i = 0; i < blend->trackCount; i++) {
        AnimationTrack* track = &blend->tracks[i];
        switch (track->targetId) {
        case LEFT_FOOT_BONE_FIRST_ID ... LEFT_FOOT_BONE_LAST_ID:
            break;
        case RIGHT_FOOT_BONE_FIRST_ID ... RIGHT_FOOT_BONE_LAST_ID:
            if (track->pos) {
                ((BlendedPositionCurve*)track->pos)->sequence = &blend->sequences[GAIT_SEQUENCE_RIGHT_FOOT];
            }
            if (track->rot) {
                ((BlendedRotationCurve*)track->rot)->sequence = &blend->sequences[GAIT_SEQUENCE_RIGHT_FOOT];
            }
            break;
        default:
            if (track->pos) {
                ((BlendedPositionCurve*)track->pos)->sequence = NULL;
            }
            if (track->rot) {
                ((BlendedRotationCurve*)track->rot)->sequence = NULL;
            }
            break;
        }
    }
    SetBlendItemWeights(blend, sizeof(GaitClip), GAIT_CLIP_COUNT, clips);
    if (out) {
        *out = blend;
    }
}

// The velocity of a gait blend: each clip's by its weight, a clip whose foot stays down longer
// than the blend's (planted) counting for more.
void SumGaitVelocities(s32 count, GaitClip* clips, BlendKeyRange* planted, Vec4* out)
{
    Vec4 share;
    Vu0::Q(*out) = Vu0::Zero();
    for (s32 i = 0; i < count; i++) {
        GaitClip* clip = &clips[i];
        Vu0::Q(share) = Vu0::FromFloat(clip->weight * (clip->leftFoot[FOOT_PHASE_PLANTED].length / planted->length));
        Vu0::Q(*out) = Vu0::MulAddX(Vu0::Q(*out), Vu0::Q(clip->velocity), Vu0::Q(share));
    }
}

// Where the foot in the air would come down on the slope of the clips slow and fast, mixed with
// fastShare of the second, with swingLeft of its swing still to go.
void PredictGaitFoothold(Character* self, GaitClip* clips, f32 swingLeft, f32 fastShare, s32 slow, s32 fast, Vec4* foothold)
{
    GaitClip* slowClip = &clips[slow];
    GaitClip* fastClip = &clips[fast];
    f32 slowShare = 1.0f - fastShare;
    f32 slowPlanted = slowShare * slowClip->leftFoot[FOOT_PHASE_PLANTED].length;
    f32 fastPlanted = fastShare * fastClip->leftFoot[FOOT_PHASE_PLANTED].length;
    f32 planted = slowPlanted + fastPlanted;
    f32 timeLeft = swingLeft * slowShare * slowClip->leftFoot[FOOT_PHASE_SWINGING].length
        + swingLeft * fastShare * fastClip->leftFoot[FOOT_PHASE_SWINGING].length;
    Vec4 start, velocity, mid, offset, turned;
    u128 slowVelocityWeight = Vu0::Scalar(slowPlanted / planted);
    u128 slowVelocity = Vu0::Q(slowClip->velocity);
    u128 fastVelocityWeight = Vu0::Scalar(fastPlanted / planted);
    u128 fastVelocity = Vu0::Q(fastClip->velocity);
    Vu0::Q(velocity) = Vu0::MulXSum(slowVelocity, slowVelocityWeight, fastVelocity, fastVelocityWeight);
    u128 probe = Vu0::Q(self->mesh.verts[self->probeIndex]);
    Vu0::Q(start) = Vu0::MulAddX(probe, Vu0::Q(velocity), Vu0::Scalar(timeLeft));
    u128 slowWeight = Vu0::Scalar(slowShare);
    u128 slowMid = Vu0::Q(slowClip->footMidpoint);
    u128 fastWeight = Vu0::Scalar(fastShare);
    u128 fastMid = Vu0::Q(fastClip->footMidpoint);
    Vu0::Q(mid) = Vu0::MulXSum(slowMid, slowWeight, fastMid, fastWeight);
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(mid), Vu0::Q(start));
    Vu0::Q(turned) = Vu0::Rotate(self->headingMatrix, Vu0::Q(offset));
    Vu0::Q(*foothold) = Vu0::Add(Vu0::Q(*self->probeVertex), Vu0::Q(turned));
}

// Whether the segment meets a collider other than self's own, and the fraction of the way to the
// nearest hit in *ratio (1 with none).
s32 CastSegmentAgainstColliders(PlacedObject* self, Vec4* from, Vec4* to, f32* ratio)
{
    Vec4 start;
    Vec4 end;
    ColliderSpan hit;
    s32 count;
    Collider** colliders;
    start = *from;
    end = *to;
    PushBackMemoryMark();
    GatherCollidersInBox(self->world, (Collider*)self, &start, &end, NULL, NULL, &count, &colliders);
    Collider* found = FindFirstColliderOnSegment(0, &start, &end, count, colliders, &hit);
    *ratio = found
        ? Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(hit.point[0]), Vu0::Q(start))))
            / Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(start), Vu0::Q(end))))
        : 1.0f;
    PopBackMemoryMark();
    return found != NULL;
}

// Fills a grid of weights, rowCount by columnCount floats stride bytes apart at out: each is its
// row's weight times its column's. The weights follow as arguments, the rows' then the columns',
// each set without its first, which is what the others leave of 1. Returns whether any changed.
s32 FillBlendWeightGrid(s32 stride, s32 rowCount, s32 columnCount, void* out, ...)
{
    f32 rows[16];
    f32 columns[16];
    double* argument = (double*)VA_START(out);
    f32 sum = 0.0f;
    s32 i;
    s32 j;
    for (i = 1; i < rowCount; i++) {
        argument++;
        rows[i] = (f32)argument[-1];
        sum += rows[i];
    }
    rows[0] = 1.0f - sum;
    sum = 0.0f;
    for (j = 1; j < columnCount; j++) {
        argument++;
        columns[j] = (f32)argument[-1];
        sum += columns[j];
    }
    columns[0] = 1.0f - sum;
    u8* cell = (u8*)out;
    s32 changed = 0;
    for (i = 0; i < rowCount; i++) {
        for (j = 0; j < columnCount; j++) {
            sum = rows[i] * columns[j];
            if (sum != *(f32*)cell) {
                *(f32*)cell = sum;
                changed = 1;
            }
            cell += stride;
        }
    }
    return changed;
}

// Weighs a gait blend each frame: between the slow and the fast clips by the speed he moves at,
// and between level ground, up and down by where the next foothold is. The three slopes' footholds
// are joined top to bottom, and the slope to use is taken from where that line meets the ground.
void UpdateGaitBlendWeights(Character* self, GaitClip* clips, BlendAnimation* blend, AnimationPlayer* player)
{
    f32 fastWeight;
    f32 downWeight;
    f32 upWeight;
    Vec4 upFoothold;
    Vec4 levelFoothold;
    Vec4 downFoothold;
    f32 hitRatio;
    if (!clips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_FAST)].anim) {
        fastWeight = 0.0f;
    } else {
        f32 aboveSlow = self->headingVelocity.x - clips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_SLOW)].velocity.x;
        f32 aboveFast = self->headingVelocity.x - clips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_FAST)].velocity.x;
        f32 slowPart = clips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_SLOW)].leftFoot[FOOT_PHASE_PLANTED].length * aboveSlow;
        fastWeight =
            slowPart / (slowPart - clips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_FAST)].leftFoot[FOOT_PHASE_PLANTED].length
                        * aboveFast);
        fastWeight = ClampBetween(fastWeight, 0.0f, 1.0f);
    }
    if (!clips[GAIT_CLIP(GAIT_SLOPE_UP, GAIT_SPEED_SLOW)].anim) {
        downWeight = 0.0f;
        upWeight = downWeight;
    } else {
        // How much of its swing the next foot to come down has left.
        BlendSequence* feet = blend->sequences;
        f32 now = player->time;
        f32 untilLeft = feet[GAIT_SEQUENCE_LEFT_FOOT].ranges[FOOT_PHASE_PLANTED].start - now;
        if (untilLeft <= 0.0f) {
            untilLeft += blend->length;
        }
        f32 leftSwing = untilLeft / feet[GAIT_SEQUENCE_LEFT_FOOT].ranges[FOOT_PHASE_SWINGING].length;
        f32 untilRight = feet[GAIT_SEQUENCE_RIGHT_FOOT].ranges[FOOT_PHASE_PLANTED].start - now;
        if (untilRight <= 0.0f) {
            untilRight += blend->length;
        }
        f32 rightSwing = untilRight / feet[GAIT_SEQUENCE_LEFT_FOOT].ranges[FOOT_PHASE_SWINGING].length;
        f32 swingLeft = MinF(rightSwing, leftSwing);
        PredictGaitFoothold(self, clips, swingLeft, fastWeight, GAIT_CLIP(GAIT_SLOPE_UP, GAIT_SPEED_SLOW),
                            GAIT_CLIP(GAIT_SLOPE_UP, GAIT_SPEED_FAST), &upFoothold);
        PredictGaitFoothold(self, clips, swingLeft, fastWeight, GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_SLOW),
                            GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_FAST), &levelFoothold);
        if (CastSegmentAgainstColliders(self, &upFoothold, &levelFoothold, &hitRatio)) {
            downWeight = 0.0f;
            upWeight = 1.0f - hitRatio;
        } else if (clips[GAIT_CLIP(GAIT_SLOPE_DOWN, GAIT_SPEED_SLOW)].anim) {
            PredictGaitFoothold(self, clips, swingLeft, fastWeight, GAIT_CLIP(GAIT_SLOPE_DOWN, GAIT_SPEED_SLOW),
                                GAIT_CLIP(GAIT_SLOPE_DOWN, GAIT_SPEED_FAST), &downFoothold);
            if (CastSegmentAgainstColliders(self, &levelFoothold, &downFoothold, &hitRatio)) {
                downWeight = hitRatio;
                upWeight = 0.0f;
            } else {
                downWeight = 1.0f;
                upWeight = 0.0f;
            }
        } else {
            downWeight = 0.0f;
            upWeight = downWeight;
        }
    }
    if (FillBlendWeightGrid(sizeof(GaitClip), GAIT_SLOPE_COUNT, GAIT_SPEED_COUNT, clips, upWeight, downWeight, fastWeight)) {
        SetBlendItemWeights(blend, sizeof(GaitClip), GAIT_CLIP_COUNT, clips);
        SumGaitVelocities(GAIT_CLIP_COUNT,
                          clips, &blend->sequences[GAIT_SEQUENCE_LEFT_FOOT].ranges[FOOT_PHASE_PLANTED],
                          &self->headingVelocity);
    }
}

// Steers a gait by the stick, on level ground: he heads its way at once (the body turns after him,
// ApplyPlayerDefaultSteering), at a speed between the slow and the fast clip's own by how far it is
// pushed.
void SetGaitBlendFromStick(f32 stickHeading, f32 stickLevel, Character* self, GaitClip* clips, BlendAnimation* blend)
{
    self->heading = stickHeading;
    if (!clips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_FAST)].anim) {
        clips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_SLOW)].weight = 1.0f;
        clips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_FAST)].weight = 0.0f;
    } else {
        clips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_FAST)].weight = stickLevel;
        clips[GAIT_CLIP(GAIT_SLOPE_LEVEL, GAIT_SPEED_SLOW)].weight = 1.0f - stickLevel;
    }
    clips[GAIT_CLIP(GAIT_SLOPE_UP, GAIT_SPEED_SLOW)].weight = 0.0f;
    clips[GAIT_CLIP(GAIT_SLOPE_DOWN, GAIT_SPEED_SLOW)].weight = 0.0f;
    clips[GAIT_CLIP(GAIT_SLOPE_UP, GAIT_SPEED_FAST)].weight = 0.0f;
    clips[GAIT_CLIP(GAIT_SLOPE_DOWN, GAIT_SPEED_FAST)].weight = 0.0f;
    SetBlendItemWeights(blend, sizeof(GaitClip), GAIT_CLIP_COUNT, clips);
    SumGaitVelocities(GAIT_CLIP_COUNT,
                      clips, &blend->sequences[GAIT_SEQUENCE_LEFT_FOOT].ranges[FOOT_PHASE_PLANTED],
                      &self->headingVelocity);
}

// Builds the blend of a strafe's clips, standing still at first.
void CreateStrafeBlend(Character* self, StrafeClip* clips, BlendAnimation** out)
{
    Vec4 startPos;
    Vec4 endPos;
    Vec4 delta;
    Vec4 scale;
    clips[STRAFE_CLIP(STRAFE_STILL, STRAFE_SIDE_RIGHT)].weight = 1.0f;
    for (s32 i = 0; i < STRAFE_CLIP_COUNT; i++) {
        StrafeClip* clip = &clips[i];
        Animation* anim = clip->anim;
        if (anim->rootMotionTrack && anim->rootMotionTrack->pos) {
            PositionCurve* curve = anim->rootMotionTrack->pos;
            curve->vt->evaluate(curve, self, 0.0f, 1.0f, 0, &startPos, NULL);
            curve = anim->rootMotionTrack->pos;
            curve->vt->evaluate(curve, self, anim->length, 1.0f, 0, &endPos, NULL);
            Vu0::Q(delta) = Vu0::Sub(Vu0::Q(endPos), Vu0::Q(startPos));
            Vu0::Q(scale) = Vu0::FromFloat(-1.0f / anim->length);
            Vu0::Q(clip->velocity) = Vu0::MulX(Vu0::Q(delta), Vu0::Q(scale));
        } else {
            // A clip that steps in place: the motion of the foot that starts out planted.
            switch (i) {
            case STRAFE_CLIP(STRAFE_SIDEWAYS, STRAFE_SIDE_RIGHT):
            case STRAFE_CLIP(STRAFE_AHEAD, STRAFE_SIDE_RIGHT):
            case STRAFE_CLIP(STRAFE_BACK, STRAFE_SIDE_RIGHT):
            case STRAFE_CLIP(STRAFE_STILL, STRAFE_SIDE_RIGHT): {
                PositionCurve* curve = FindAnimationTrackForObject(clip->anim, self->leftFoot)->pos;
                curve->vt->evaluate(curve, self->leftFoot, 0.0f, 1.0f, 0, NULL, &clip->velocity);
                break;
            }
            case STRAFE_CLIP(STRAFE_SIDEWAYS, STRAFE_SIDE_LEFT):
            case STRAFE_CLIP(STRAFE_AHEAD, STRAFE_SIDE_LEFT):
            case STRAFE_CLIP(STRAFE_BACK, STRAFE_SIDE_LEFT):
            case STRAFE_CLIP(STRAFE_STILL, STRAFE_SIDE_LEFT): {
                PositionCurve* curve = FindAnimationTrackForObject(clip->anim, self->rightFoot)->pos;
                curve->vt->evaluate(curve, self->rightFoot, 0.0f, 1.0f, 0, NULL, &clip->velocity);
                break;
            }
            }
        }
    }
    BuildCombinedBlendAnimation(self, sizeof(StrafeClip), STRAFE_CLIP_COUNT, clips, 0, NULL, NULL, out);
    SetBlendItemWeights(*out, sizeof(StrafeClip), STRAFE_CLIP_COUNT, clips);
}

// Weighs the clips of one side by headingVelocity, at the clips' rate of play: each direction by the
// part of that direction's motion it takes, at least 0 and at most 1 in all; standing still takes
// the rest.
static inline void WeighStrafeClips(Player* self, StrafeClip* clips, s32 side, f32 rate)
{
    StrafeClip* sideways = &clips[STRAFE_CLIP(STRAFE_SIDEWAYS, side)];
    StrafeClip* ahead = &clips[STRAFE_CLIP(STRAFE_AHEAD, side)];
    StrafeClip* back = &clips[STRAFE_CLIP(STRAFE_BACK, side)];
    StrafeClip* still = &clips[STRAFE_CLIP(STRAFE_STILL, side)];
    u128 sidewaysVelocity = Vu0::Q(sideways->velocity);
    f32 sidewaysScale = rate * Vu0::ToFpuFloat(Vu0::Dot(sidewaysVelocity, sidewaysVelocity));
    f32 sidewaysPart = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(self->headingVelocity), sidewaysVelocity)) / sidewaysScale;
    u128 aheadVelocity = Vu0::Q(ahead->velocity);
    f32 aheadScale = rate * Vu0::ToFpuFloat(Vu0::Dot(aheadVelocity, aheadVelocity));
    u128 backVelocity = Vu0::Q(back->velocity);
    f32 backScale = rate * Vu0::ToFpuFloat(Vu0::Dot(backVelocity, backVelocity));
    f32 sidewaysWeight = MaxF(sidewaysPart, 0.0f);
    sideways->weight = sidewaysWeight;
    f32 aheadWeight = MaxF(Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->headingVelocity), aheadVelocity)) / aheadScale, 0.0f);
    ahead->weight = aheadWeight;
    f32 backWeight = MaxF(Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->headingVelocity), Vu0::Q(back->velocity))) / backScale, 0.0f);
    back->weight = backWeight;
    f32 sum = sidewaysWeight + aheadWeight + backWeight;
    if (sum < 1.0f) {
        still->weight = 1.0f - sum;
    } else {
        sideways->weight = sidewaysWeight / sum;
        ahead->weight = aheadWeight / sum;
        back->weight = backWeight / sum;
        still->weight = 0.0f;
    }
}

// Weighs a strafe blend each frame by headingVelocity, with the clips of the side he strafes to:
// chosen once and kept until the move ends or its clip loops (Player::strafeSide). headingVelocity
// then becomes what the weighed clips give.
void UpdateStrafeBlendWeights(Player* self, StrafeClip* clips, BlendAnimation* blend)
{
    Vec4 sum;
    f32 rate = self->stateAnimPlayer->speed;
    if (self->strafeSide == STRAFE_SIDE_NONE) {
        if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->headingVelocity),
                                  Vu0::Q(clips[STRAFE_CLIP(STRAFE_SIDEWAYS,
                                                           STRAFE_SIDE_RIGHT)].velocity))) < 0.0f) {
            self->strafeSide = STRAFE_SIDE_LEFT;
        } else {
            self->strafeSide = STRAFE_SIDE_RIGHT;
        }
    }
    for (s32 i = 0; i < STRAFE_CLIP_COUNT; i++) {
        clips[i].weight = 0.0f;
    }
    switch (self->strafeSide) {
    case STRAFE_SIDE_NONE:
        break;
    case STRAFE_SIDE_RIGHT:
        WeighStrafeClips(self, clips, STRAFE_SIDE_RIGHT, rate);
        break;
    case STRAFE_SIDE_LEFT:
        WeighStrafeClips(self, clips, STRAFE_SIDE_LEFT, rate);
        break;
    }
    Vu0::Q(sum) = Vu0::Zero();
    for (s32 i = 0; i < STRAFE_CLIP_COUNT; i++) {
        StrafeClip* clip = &clips[i];
        Vu0::Q(sum) = Vu0::MulAddX(Vu0::Q(sum), Vu0::Q(clip->velocity), Vu0::LoadScalar(clip->weight));
    }
    Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(sum), Vu0::Scalar(rate));
    SetBlendItemWeights(blend, sizeof(StrafeClip), STRAFE_CLIP_COUNT, clips);
}

// headingVelocity for the way the stick points while he strafes, his facing kept: the clips of the
// side it points to, each direction by the stick's part along it. While a side is held, a push to
// the other side does not count.
// Bug: the two thresholds are speeds, but the caller passes the stick's level (0 to 1), which never
// reaches them.
void SetStrafeVelocityFromStick(Player* self, const StrafeClip* clips, BlendAnimation* blend, f32 stickHeading, f32 stickLevel)
{
    Vec4 stick; // x ahead, y to his left
    ComputePolarOffset(&stick, stickHeading - self->heading, stickLevel, 0.0f);
    f32 side;   // a StrafeSide
    if (stick.y > 10.0f) {
        if (self->strafeSide == STRAFE_SIDE_RIGHT) {
            stick.y = 0.0f;
            side = STRAFE_SIDE_RIGHT;
        } else {
            side = STRAFE_SIDE_LEFT;
        }
    } else if (stick.y < -10.0f) {
        if (self->strafeSide == STRAFE_SIDE_LEFT) {
            stick.y = 0.0f;
            side = STRAFE_SIDE_LEFT;
        } else {
            side = STRAFE_SIDE_RIGHT;
        }
    } else if (self->strafeSide == STRAFE_SIDE_NONE) {
        side = STRAFE_SIDE_RIGHT;
    } else {
        side = self->strafeSide;
    }
    if (side == STRAFE_SIDE_LEFT) {
        u128 left = Vu0::Scalar(stick.y);
        u128 ahead = Vu0::Scalar(Greater(stick.x, 0.0f));
        u128 back = Vu0::Scalar(-Lesser(stick.x, 0.0f));
        Vu0::Q(self->headingVelocity) =
            Vu0::MulXSum3(Vu0::Q(clips[STRAFE_CLIP(STRAFE_SIDEWAYS, STRAFE_SIDE_LEFT)].velocity),
                          left, Vu0::Q(clips[STRAFE_CLIP(STRAFE_AHEAD, STRAFE_SIDE_LEFT)].velocity), ahead,
                          Vu0::Q(clips[STRAFE_CLIP(STRAFE_BACK, STRAFE_SIDE_LEFT)].velocity), back);
    } else {
        u128 right = Vu0::Scalar(-stick.y);
        u128 ahead = Vu0::Scalar(Greater(stick.x, 0.0f));
        u128 back = Vu0::Scalar(-Lesser(stick.x, 0.0f));
        Vu0::Q(self->headingVelocity) =
            Vu0::MulXSum3(Vu0::Q(clips[STRAFE_CLIP(STRAFE_SIDEWAYS, STRAFE_SIDE_RIGHT)].velocity),
                          right, Vu0::Q(clips[STRAFE_CLIP(STRAFE_AHEAD, STRAFE_SIDE_RIGHT)].velocity), ahead,
                          Vu0::Q(clips[STRAFE_CLIP(STRAFE_BACK, STRAFE_SIDE_RIGHT)].velocity), back);
    }
    self->headingVelocity.z = 0.0f;
    Vu0::Q(self->headingVelocity) = Vu0::MulX(Vu0::Q(self->headingVelocity), Vu0::LoadScalar(self->stateAnimPlayer->speed));
}
