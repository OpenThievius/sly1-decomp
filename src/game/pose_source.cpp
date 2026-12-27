// SPDX-License-Identifier: CC0-1.0
// The pose sources (pose_source.h): how one is created and copied, how the pose is put on its owner, and most kinds:
// the owner's rest pose, a stored one, a linked one, an offset to the next source, an aim along the velocity and an
// animation's track. The sum of layers is in layer_sum_pose_source.cpp, the aim at a target in
// target_aim_pose_source.cpp.
#include "common.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "class_id.h"
#include "ramp_profile.h"
#include "placed_object.h"
#include "collider.h"
#include "world.h"
#include "animation.h"
#include "pose_source.h"
#include "anim_curve.h"
#include "normalize.h"
#include "vector_tests.h"
#include "functions/class_descriptors.h"
#include "functions/collider.h"
#include "functions/curve_segment.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/heap.h"
#include "functions/math_helpers.h"
#include "functions/matrix.h"
#include "functions/object_list.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "functions/pose_source.h"
#include "functions/slot_pool.h"
#include "functions/vector_math.h"
#include "functions/world.h"

// Below this a distance, an angle or a speed counts as zero.
#define POSE_EPSILON 1e-4f

RampProfile g_morphRampProfile = { 3.0f, 1.0f, 0.1f, 0.0f };

// Creates a pose source of a kind for owner. InsertPoseSource then puts it in the owner's list.
PoseSource* CreatePoseSource(World* world, PlacedObject* owner, const PoseSourceMethods* methods)
{
    PoseSource* source = (PoseSource*)PopZeroedFreeSlot(&world->poseSourcePool);
    source->vt = methods;
    methods->init(source, owner);
    return source;
}

// Creates a copy of a pose source for another owner.
PoseSource* ClonePoseSource(PoseSource* self, World* world, PlacedObject* owner)
{
    PoseSource* source = CreatePoseSource(world, owner, &g_restPoseSourceMethods);
    source->vt->copy(source, self);
    return source;
}

void CopyPoseSource(PoseSource* self, PoseSource* src)
{
    PoseSourceLink savedLink = self->link;
    PlacedObject* savedOwner = self->owner;
    CopyMemory(self, src, g_currentWorld->poseSourcePool.size);
    self->link = savedLink;
    self->owner = savedOwner;
}

void InitPoseSource(PoseSource* self, PlacedObject* owner)
{
    self->owner = owner;
    self->positionMode = self->rotationMode = self->scaleMode = self->morphMode = POSE_SOURCE_MODE_UNSET;
}

// Removes the source and has the owner choose its sources again. If that leaves the owner without one for its
// position (or rotation) and the flags say so, a collider goes on with the velocity (or spin) it has as far as
// its anchor lets it, and any other object stops.
void ReleasePoseSource(PoseSource* self, s32 flags)
{
    PlacedObject* owner = self->owner;
    Vec4 constrained;
    RemoveFromList(&owner->poseSources, self);
    PoseSource* positionSource = owner->positionSource;
    PoseSource* rotationSource = owner->rotationSource;
    owner->descriptor()->chooseActivePoseSources(owner);
    if (self == positionSource && !owner->positionSource && (flags & RELEASE_CONSTRAIN_VELOCITY) != 0) {
        if ((owner->desc->flags & CLASS_FLAG_COLLIDER) != 0) {
            ConstrainColliderVector((Collider*)owner, &((Collider*)owner)->linearAnchor, &owner->velocity, &constrained, NULL);
            owner->descriptor()->setVelocity(owner, &constrained);
        } else {
            SetPlacedObjectVelocity(owner, &g_zeroVector);
        }
    }
    if (self == rotationSource && !owner->rotationSource && (flags & RELEASE_CONSTRAIN_SPIN) != 0) {
        if ((owner->desc->flags & CLASS_FLAG_COLLIDER) != 0) {
            ConstrainColliderVector((Collider*)owner, &((Collider*)owner)->angularAnchor, &owner->spin,
                                    &constrained, NULL);
            owner->descriptor()->setSpin(owner, &constrained);
        } else {
            SetPlacedObjectSpin(owner, &g_zeroVector);
        }
    }
    PushFreeSlot(&owner->world->poseSourcePool, self);
}

void GetRestPosition(PoseSource* self, f32 lead, Vec4* outPosition, Vec4* outVelocity)
{
    *outPosition = self->owner->initialPos;
    *outVelocity = g_zeroVector;
    if (self->owner->descriptor()->adjustPosePosition) {
        self->owner->descriptor()->adjustPosePosition(self->owner, outPosition, outVelocity);
    }
}

void GetRestRotation(PoseSource* self, f32 lead, Mat3* outRotation, Vec4* outSpin)
{
    *outRotation = self->owner->initialRot;
    *outSpin = g_zeroVector;
    self->owner->descriptor()->applyFrameOffsetToPose(self->owner, outRotation, outSpin);
}

void GetRestChainTwist(PoseSource* self, f32* outTwist, f32* outRate)
{
    *outTwist = self->owner->linkRecord->restChainTwist;
    *outRate = 0.0f;
}

void GetIdentityScaleMatrix(PoseSource* self, Mat3* out)
{
    *out = g_identityMatrix;
}

f32 GetRestMorphWeight(PoseSource* self, s32 channel)
{
    return self->owner->model.defaultMorphWeights[channel];
}

// Sets the position and rotation modes to the owner's defaults, or for an owner that names none, to ramp for
// a collider and to snap for a locked one or an object that is not a collider.
void ChoosePoseSourceModes(PoseSource* self)
{
    PlacedObject* owner = self->owner;
    Collider* collider = (owner->desc->flags & CLASS_FLAG_COLLIDER) ? (Collider*)owner : NULL;
    s32 positionMode = owner->defaultPositionMode;
    if (positionMode != POSE_SOURCE_MODE_UNSET) {
        self->positionMode = positionMode;
    } else if (!collider || collider->linearAnchor.mode == ANCHOR_LOCKED) {
        self->positionMode = POSE_SOURCE_MODE_SNAP;
    } else {
        self->positionMode = POSE_SOURCE_MODE_RAMP;
    }
    s32 rotationMode = owner->defaultRotationMode;
    if (rotationMode != POSE_SOURCE_MODE_UNSET) {
        self->rotationMode = rotationMode;
    } else if (!collider || collider->angularAnchor.mode == ANCHOR_LOCKED) {
        self->rotationMode = POSE_SOURCE_MODE_SNAP;
    } else {
        self->rotationMode = POSE_SOURCE_MODE_RAMP;
    }
}

// Puts the owner in the source's pose now, not at its next step: the parts this source gives that are in
// snap mode, or with force all it gives.
void ApplyPoseSource(PoseSource* self, s32 force)
{
    PlacedObject* owner = self->owner;

    if (self == owner->positionSource && (force != 0 || self->positionMode == POSE_SOURCE_MODE_SNAP)) {
        Vec4 position;
        Vec4 velocity;
        self->vt->getPosition(self, 0.0f, &position, &velocity);
        owner->descriptor()->setPosition(owner, &position);
        owner->descriptor()->setVelocity(owner, &velocity);
    }
    if (self == owner->rotationSource && (force != 0 || self->rotationMode == POSE_SOURCE_MODE_SNAP)) {
        Vec4 spin;
        Mat3 rotation;
        self->vt->getRotation(self, 0.0f, &rotation, &spin);
        owner->descriptor()->setRotation(owner, &rotation);
        owner->descriptor()->setSpin(owner, &spin);
    }
}

// The acceleration of an object on a spring to a target: the pull of positionSpring toward the target's
// position, and that of velocitySpring toward its velocity, which at most reaches it within the frame.
void ComputePositionSpringAcceleration(PlacedObject* self, f32 dt, Vec4* targetPos, Vec4* targetVelocity, Vec4* out)
{
    Vec4 acceleration = g_zeroVector;
    Vec4 offset;
    if (self->positionSpring) {
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*targetPos), Vu0::Q(self->pos));
        f32 distance = Vu0::ToFloat(Vu0::Length(Vu0::Q(offset)));
        if (distance > POSE_EPSILON) {
            f32 strength = EvalSpringGains(self->positionSpring->gains, distance);
            Vu0::Q(acceleration) = Vu0::MulX(Vu0::Q(offset), Vu0::Scalar(strength));
        }
    }
    if (self->velocitySpring) {
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*targetVelocity), Vu0::Q(self->velocity));
        f32 difference = Vu0::ToFloat(Vu0::Length(Vu0::Q(offset)));
        if (difference > POSE_EPSILON) {
            f32 strength = EvalDampingGains(self->velocitySpring->gains, difference, dt);
            Vu0::Q(acceleration) = Vu0::MulAddX(Vu0::Q(acceleration), Vu0::Q(offset), Vu0::Scalar(strength));
        }
    }
    *out = acceleration;
}

// The step of the clock the owner runs on.
static inline f32 GetOwnerClockStep(PlacedObject* owner)
{
    if (owner->frameStepClock != 0) {
        return g_gameClock.step;
    }
    return g_gameClock.dt;
}

// The time of the clock the owner runs on.
static inline f32 GetOwnerClockTime(PlacedObject* owner)
{
    if (owner->frameStepClock != 0) {
        return g_gameClock.elapsed;
    }
    return g_gameClock.time;
}

// Moves the owner toward the position the source gives, by a frame's step, as positionMode says.
void ApplyPoseSourcePosition(PoseSource* self)
{
    PlacedObject* owner = self->owner;
    Vec4 sourcePos;
    Vec4 sourceVelocity;
    f32 dt = GetOwnerClockStep(owner);
    f32 now = GetOwnerClockTime(owner);
    self->vt->getPosition(self, 0.0f, &sourcePos, &sourceVelocity);
    switch (self->positionMode) {
    case POSE_SOURCE_MODE_SNAP:
    case POSE_SOURCE_MODE_SETTLED:
        owner->pos = sourcePos;
        owner->velocity = sourceVelocity;
        break;
    case POSE_SOURCE_MODE_SPRING: {
        Vec4 acceleration;
        ComputePositionSpringAcceleration(owner, dt, &sourcePos, &sourceVelocity, &acceleration);
        Vu0::Q(acceleration) = Vu0::Add(Vu0::Q(acceleration), Vu0::Q(owner->acceleration));
        Vu0::Set(owner->pos, Vu0::MulAddX2WeightFirst(Vu0::Vec::Of(owner->pos),
                                                      Vu0::Vec::Scalar(dt), Vu0::Vec::Of(owner->velocity),
                                                      Vu0::Vec::Scalar(dt * (dt * 0.5f)), Vu0::Vec::Of(acceleration)));
        Vu0::Set(owner->velocity, Vu0::MulAddX(Vu0::Vec::Of(owner->velocity), Vu0::Vec::Of(acceleration), Vu0::Vec::Scalar(dt)));
        break;
    }
    case POSE_SOURCE_MODE_RAMP:
    case POSE_SOURCE_MODE_RAMP_BY_END:
    case POSE_SOURCE_MODE_RAMP_HOLD: {
        Vec4 offset;
        Vec4 dir;
        Vec4 sideVelocity;
        RampProfile profile;
        f32 speed;
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(sourcePos), Vu0::Q(owner->pos));
        dir = offset;
        f32 dist;
        Vu0::Set(dir, NormalizeOrWithLength(Vu0::V(dir), Vu0::V(g_unitXVector), dist));
        // The owner's ramp is relative to the source, which may be moving itself.
        f32 alongSpeed = SplitVectorAlongAxis(&sourceVelocity, &dir, NULL, &sideVelocity);
        profile.ramp.maxSpeed = owner->positionRamp->ramp.maxSpeed + alongSpeed;
        profile.ramp.endSpeed = owner->positionRamp->ramp.endSpeed + alongSpeed;
        profile.ramp.rampTime = owner->positionRamp->ramp.rampTime;
        f32 reach = ApproachValueWithRamp(0.0f, dist, dt, &profile.ramp, &speed);
        if (self->positionMode == POSE_SOURCE_MODE_RAMP_BY_END) {
            // How far a steady approach goes in this step to arrive by the end time.
            f32 end = self->endTime;
            f32 minReach = now < end ? dist * dt / (end - now + dt) : dist;
            if (reach < minReach) {
                reach = minReach;
                speed = reach / dt;
            }
        }
        if (dist <= reach) {
            owner->pos = sourcePos;
            owner->velocity = sourceVelocity;
            if (self->positionMode != POSE_SOURCE_MODE_RAMP_HOLD) {
                self->positionMode = POSE_SOURCE_MODE_SETTLED;
            }
        } else {
            Vu0::Set(owner->pos, Vu0::MulAddX(Vu0::Vec::Of(owner->pos), Vu0::Vec::Of(dir), Vu0::Vec::Scalar(reach)));
            Vu0::Set(owner->velocity, Vu0::MulAddX(Vu0::Vec::Of(sideVelocity), Vu0::Vec::Of(dir), Vu0::Vec::LoadScalar(speed)));
        }
        break;
    }
    case POSE_SOURCE_MODE_TIMED_BLEND: {
        f32 end = self->endTime;
        f32 left = end - now;
        if (left < dt) {
            // Arrived: go on with the source for the rest of the frame.
            Vu0::Q(owner->pos) = Vu0::MulAddX(Vu0::Q(sourcePos), Vu0::Q(sourceVelocity), Vu0::Scalar(now + dt - end));
            owner->velocity = sourceVelocity;
        } else {
            Vec4 nextPos;
            Vec4 nextVelocity;
            EvaluateHermiteVectorSegment(left, dt, 1.0f, &owner->pos, &owner->velocity, &sourcePos, &sourceVelocity,
                                         &nextPos, &nextVelocity, NULL);
            owner->pos = nextPos;
            owner->velocity = nextVelocity;
        }
        break;
    }
    }
}

// The angular acceleration of an object on a spring to a target: the pull of rotationSpring toward the
// target's rotation, and that of spinSpring toward its spin, which at most reaches it within the frame.
void ComputeRotationSpringAcceleration(PlacedObject* self, f32 dt, Mat3* targetRot, Vec4* targetSpin, Vec4* out)
{
    Vec4 acceleration = g_zeroVector;
    if (self->rotationSpring) {
        Mat3 turn;
        Vec4 axis;
        f32 angle;
        ComputeTurnBetweenRotations(&self->rot, targetRot, &turn);
        ConvertMatrixToAxisAngle(&turn, &angle, &axis);
        if (angle > POSE_EPSILON) {
            f32* spring = self->rotationSpring->gains;
            f32 strength = spring[2] * angle * angle + spring[1] * angle + spring[0];
            Vu0::Q(acceleration) = Vu0::MulX(Vu0::Q(axis), Vu0::Scalar(strength));
        }
    }
    if (self->spinSpring) {
        Vec4 offset;
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*targetSpin), Vu0::Q(self->spin));
        f32 difference = Vu0::ToFloat(Vu0::Length(Vu0::Q(offset)));
        if (difference > POSE_EPSILON) {
            f32 strength = EvalDampingGains(self->spinSpring->gains, difference, dt);
            Vu0::Q(acceleration) = Vu0::MulAddX(Vu0::Q(acceleration), Vu0::Q(offset), Vu0::Scalar(strength));
        }
    }
    *out = acceleration;
}

// Moves the twist of the owner's two-segment chain toward the source's by a step of dt.
static inline void ApproachChainTwist(PlacedObject* owner, f32 sourceTwist, f32 dt)
{
    owner->linkRecord->chainTwist =
        ApproachValueWithRamp(owner->linkRecord->chainTwist, sourceTwist, dt, &owner->rotationRamp->ramp,
                              &owner->linkRecord->chainTwistRate);
}

// Turns the owner by a rotation in its parent's frame.
static inline void TurnOwnerBy(PlacedObject* owner, const Mat3& turn)
{
    MulRotationInto(&owner->rot, turn, owner->rot);
    OrthonormalizeMatrix(&owner->rot);
}

// Moves the owner's rotation and its spin on by dt, with the spin changing at the given acceleration.
static inline void StepOwnerRotation(PlacedObject* owner, const Vec4& acceleration, f32 dt)
{
    Vec4 step;
    Mat3 turn;
    Vu0::Vec dtScalar = Vu0::Vec::ScalarInGpr(dt);
    Vu0::Set(step, Vu0::MulXSum(Vu0::Vec::Of(owner->spin), dtScalar, Vu0::Vec::Of(acceleration),
                                Vu0::Vec::Scalar(dt * (dt * 0.5f))));
    BuildRotationFromVector(&step, &turn);
    TurnOwnerBy(owner, turn);
    Vu0::Set(owner->spin, Vu0::MulAddX(Vu0::Vec::Of(owner->spin), Vu0::Vec::Of(acceleration), Vu0::Vec::ScalarInGpr(dt)));
}

// Turns the owner toward the rotation the source gives, by a frame's step, as rotationMode says, and with it
// the twist of the owner's two-segment chain. A ramp settles once both have arrived.
void ApplyPoseSourceRotation(PoseSource* self)
{
    PlacedObject* owner = self->owner;
    f32 dt = GetOwnerClockStep(owner);
    f32 now = GetOwnerClockTime(owner);
    Mat3 sourceRot;
    Vec4 sourceSpin;
    self->vt->getRotation(self, 0.0f, &sourceRot, &sourceSpin);
    f32 sourceTwist;
    f32 sourceTwistRate;
    s32 hasTwist;
    if (owner->linkRecord && (owner->linkRecord->flags & LINK_TWO_SEGMENT_CHAIN)) {
        self->vt->getChainTwist(self, &sourceTwist, &sourceTwistRate);
        hasTwist = 1;
    } else {
        hasTwist = 0;
    }
    switch (self->rotationMode) {
    case POSE_SOURCE_MODE_SNAP:
    case POSE_SOURCE_MODE_SETTLED:
        owner->rot = sourceRot;
        owner->spin = sourceSpin;
        if (hasTwist) {
            owner->linkRecord->chainTwist = sourceTwist;
            owner->linkRecord->chainTwistRate = sourceTwistRate;
        }
        break;
    case POSE_SOURCE_MODE_SPRING: {
        Vec4 acceleration;
        ComputeRotationSpringAcceleration(owner, dt, &sourceRot, &sourceSpin, &acceleration);
        Vu0::Q(acceleration) = Vu0::Add(Vu0::Q(acceleration), Vu0::Q(owner->spinAcceleration));
        StepOwnerRotation(owner, acceleration, dt);
        if (hasTwist) {
            ApproachChainTwist(owner, sourceTwist, dt);
        }
        break;
    }
    case POSE_SOURCE_MODE_RAMP:
    case POSE_SOURCE_MODE_RAMP_BY_END:
    case POSE_SOURCE_MODE_RAMP_HOLD: {
        Mat3 turn;
        Vec4 axis;
        Vec4 sideSpin;
        RampProfile profile;
        f32 angle;
        f32 rate;
        s32 settled = 0;
        ComputeTurnBetweenRotations(&owner->rot, &sourceRot, &turn);
        ConvertMatrixToAxisAngle(&turn, &angle, &axis);
        // The owner's ramp is relative to the source, which may be turning itself.
        f32 alongRate = SplitVectorAlongAxis(&sourceSpin, &axis, NULL, &sideSpin);
        profile.ramp.maxSpeed = owner->rotationRamp->ramp.maxSpeed + alongRate;
        profile.ramp.endSpeed = owner->rotationRamp->ramp.endSpeed + alongRate;
        profile.ramp.rampTime = owner->rotationRamp->ramp.rampTime;
        f32 reach = ApproachValueWithRamp(0.0f, angle, dt, &profile.ramp, &rate);
        if (self->rotationMode == POSE_SOURCE_MODE_RAMP_BY_END) {
            // How far a steady approach goes in this step to arrive by the end time.
            f32 end = self->endTime;
            f32 minReach = now < end ? angle * dt / (end - now + dt) : angle;
            if (reach < minReach) {
                reach = minReach;
                rate = reach / dt;
            }
        }
        if (angle <= reach) {
            owner->rot = sourceRot;
            owner->spin = sourceSpin;
            settled = self->rotationMode != POSE_SOURCE_MODE_RAMP_HOLD;
        } else {
            BuildAxisAngleMatrix(&axis, reach, &turn);
            TurnOwnerBy(owner, turn);
            Vu0::Q(owner->spin) = Vu0::MulAddX(Vu0::Q(sideSpin), Vu0::Q(axis), Vu0::LoadScalar(rate));
        }
        if (hasTwist) {
            ApproachChainTwist(owner, sourceTwist, dt);
            if (owner->linkRecord->chainTwist != sourceTwist) {
                settled = 0;
            }
        }
        if (settled) {
            self->rotationMode = POSE_SOURCE_MODE_SETTLED;
        }
        break;
    }
    case POSE_SOURCE_MODE_TIMED_BLEND: {
        f32 left = self->endTime - now;
        if (left <= dt) {
            if (IsVectorNegligible(Vu0::Q(sourceSpin), POSE_EPSILON)) {
                owner->rot = sourceRot;
                owner->spin = g_zeroVector;
            } else {
                // Arrived: go on with the source for the rest of the frame.
                Vec4 step;
                Mat3 turn;
                Vu0::Q(step) = Vu0::MulX(Vu0::Q(sourceSpin), Vu0::Scalar(now + dt - self->endTime));
                BuildRotationFromVector(&step, &turn);
                owner->rot = MulRotation(turn, sourceRot);
                owner->spin = sourceSpin;
            }
            if (hasTwist) {
                owner->linkRecord->chainTwist = sourceTwist;
                owner->linkRecord->chainTwistRate = 0.0f;
            }
        } else {
            Mat3 nextRot;
            Vec4 nextSpin;
            BlendRotationsWithSpin(left, dt, 1.0f, &owner->rot, &owner->spin, &sourceRot, &sourceSpin, &nextRot,
                                   &nextSpin, NULL);
            owner->rot = nextRot;
            owner->spin = nextSpin;
            if (hasTwist) {
                EvaluateHermiteSegment(left, dt, 1.0f, owner->linkRecord->chainTwist, owner->linkRecord->chainTwistRate,
                                       sourceTwist, sourceTwistRate, &owner->linkRecord->chainTwist,
                                       &owner->linkRecord->chainTwistRate, NULL);
            }
        }
        break;
    }
    }
}

// Moves the weight of a morph channel of the owner's model toward the one the source gives, by a frame's
// step.
void ApplyPoseSourceMorphWeight(PoseSource* self, s32 channel)
{
    f32 target = self->vt->getMorphWeight(self, channel);
    switch (self->morphMode) {
    case POSE_SOURCE_MODE_SNAP:
        self->owner->model.morphWeights[channel] = target;
        break;
    case POSE_SOURCE_MODE_RAMP: {
        f32 current = self->owner->model.morphWeights[channel];
        self->owner->model.morphWeights[channel] =
            ApproachValueWithRamp(current, target, GetOwnerClockStep(self->owner), &g_morphRampProfile.ramp, NULL);
        break;
    }
    }
}

// The position and velocity an object is to have lead seconds ahead: its source's, or where its velocity
// takes it.
void GetPlacedObjectPositionAhead(PlacedObject* self, f32 lead, Vec4* outPosition, Vec4* outVelocity)
{
    PoseSource* source = self->positionSource;
    if (lead == 0.0f) {
        *outPosition = self->pos;
        *outVelocity = self->velocity;
    } else if (source) {
        source->vt->getPosition(source, lead, outPosition, outVelocity);
    } else {
        u128 velocity = Vu0::Q(self->velocity);
        Vu0::Q(*outVelocity) = velocity;
        Vu0::Q(*outPosition) = Vu0::Add(Vu0::Q(self->pos), Vu0::MulX(velocity, Vu0::Scalar(lead)));
    }
}

// The rotation and spin an object is to have lead seconds ahead, in the same way.
void GetPlacedObjectRotationAhead(PlacedObject* self, f32 lead, Mat3* outRotation, Vec4* outSpin)
{
    Vec4 turn;
    Mat3 turnRotation;
    PoseSource* source = self->rotationSource;
    if (lead == 0.0f) {
        *outRotation = self->rot;
        *outSpin = self->spin;
    } else if (source) {
        source->vt->getRotation(source, lead, outRotation, outSpin);
    } else {
        u128 spin = Vu0::Q(self->spin);
        Vu0::Q(*outSpin) = spin;
        Vu0::Q(turn) = Vu0::MulX(spin, Vu0::Scalar(lead));
        BuildRotationFromVector(&turn, &turnRotation);
        MulRotationInto(outRotation, turnRotation, self->rot);
    }
}

// Has the owner ramp to the source again, after a change that may have put it off its pose.
void UnsettlePoseSource(PoseSource* self)
{
    if (self->positionMode == POSE_SOURCE_MODE_SETTLED) {
        self->positionMode = POSE_SOURCE_MODE_RAMP;
    }
    if (self->rotationMode == POSE_SOURCE_MODE_SETTLED) {
        self->rotationMode = POSE_SOURCE_MODE_RAMP;
    }
}

void InitStoredPoseSource(StoredPoseSource* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    self->pos = owner->initialPos;
    self->rot = owner->initialRot;
    LinkRecord* link = owner->linkRecord;
    if (link && link->flags & LINK_TWO_SEGMENT_CHAIN) {
        self->chainTwist = link->restChainTwist;
    }
    self->scale = g_identityMatrix;
    self->morphWeightCount = owner->model.morphWeightCount;
    self->morphWeights = owner->model.defaultMorphWeights;
}

void GetStoredPosition(StoredPoseSource* self, f32 lead, Vec4* outPosition, Vec4* outVelocity)
{
    *outPosition = self->pos;
    *outVelocity = self->velocity;
    if (self->owner->descriptor()->adjustPosePosition) {
        self->owner->descriptor()->adjustPosePosition(self->owner, outPosition, outVelocity);
    }
}

void GetStoredRotation(StoredPoseSource* self, f32 lead, Mat3* outRotation, Vec4* outSpin)
{
    *outRotation = self->rot;
    *outSpin = self->spin;
    self->owner->descriptor()->applyFrameOffsetToPose(self->owner, outRotation, outSpin);
}

void GetStoredChainTwist(StoredPoseSource* self, f32* outTwist, f32* outRate)
{
    *outTwist = self->chainTwist;
    *outRate = self->chainTwistRate;
}

void GetStoredScaleMatrix(StoredPoseSource* self, Mat3* out)
{
    *out = self->scale;
}

f32 GetStoredMorphWeight(StoredPoseSource* self, s32 channel)
{
    return self->morphWeights[channel];
}

void InitLinkedPoseSource(LinkedPoseSource* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    self->pos = &owner->initialPos;
    self->rot = &owner->initialRot;
    self->morphWeightCount = &owner->model.morphWeightCount;
    self->velocity = &g_zeroVector;
    self->spin = &g_zeroVector;
    self->morphWeights = owner->model.defaultMorphWeights;
    LinkRecord* link = owner->linkRecord;
    if (link && link->flags & LINK_TWO_SEGMENT_CHAIN) {
        self->chainTwistRate = &g_zeroVector.x;
        self->chainTwist = &link->restChainTwist;
    }
    self->scale = &g_identityMatrix;
}

void GetLinkedPosition(LinkedPoseSource* self, f32 lead, Vec4* outPosition, Vec4* outVelocity)
{
    *outPosition = *self->pos;
    *outVelocity = *self->velocity;
    if (self->owner->descriptor()->adjustPosePosition) {
        self->owner->descriptor()->adjustPosePosition(self->owner, outPosition, outVelocity);
    }
}

void GetLinkedRotation(LinkedPoseSource* self, f32 lead, Mat3* outRotation, Vec4* outSpin)
{
    *outRotation = *self->rot;
    *outSpin = *self->spin;
    self->owner->descriptor()->applyFrameOffsetToPose(self->owner, outRotation, outSpin);
}

void GetLinkedChainTwist(LinkedPoseSource* self, f32* outTwist, f32* outRate)
{
    *outTwist = *self->chainTwist;
    *outRate = *self->chainTwistRate;
}

void GetLinkedScaleMatrix(LinkedPoseSource* self, Mat3* out)
{
    *out = *self->scale;
}

f32 GetLinkedMorphWeight(LinkedPoseSource* self, s32 channel)
{
    return self->morphWeights[channel];
}

void InitOffsetPoseSource(StoredPoseSource* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    CopyMat3(&self->rot, &g_identityMatrix);
    CopyMat3(&self->scale, &g_identityMatrix);
}

// The parts of a pose an offset source takes from the source after it.
enum PoseSourcePart {
    POSE_SOURCE_PART_POSITION,
    POSE_SOURCE_PART_ROTATION,      // with the chain twist
    POSE_SOURCE_PART_SCALE,
};

// The mode (a PoseSourceMode) a source has for a part of the pose.
static inline s32 GetPoseSourcePartMode(const PoseSource* source, PoseSourcePart part)
{
    if (part == POSE_SOURCE_PART_POSITION) {
        return source->positionMode;
    }
    if (part == POSE_SOURCE_PART_ROTATION) {
        return source->rotationMode;
    }
    return source->scaleMode;
}

// The next source down the owner's list that gives a part of the pose; null when a source ends the chain or
// none does.
static inline PoseSource* FindNextGivingSource(PoseSource* self, PoseSourcePart part)
{
    PoseSource* next = self;
    while ((next = next->link.next)) {
        s32 mode = GetPoseSourcePartMode(next, part);
        if (mode == POSE_SOURCE_MODE_END_OF_CHAIN) {
            next = NULL;
            break;
        }
        if (mode != POSE_SOURCE_MODE_UNSET) {
            break;
        }
    }
    return next;
}

void GetOffsetPosition(StoredPoseSource* self, f32 lead, Vec4* outPosition, Vec4* outVelocity)
{
    PoseSource* next = FindNextGivingSource(self, POSE_SOURCE_PART_POSITION);
    if (next) {
        next->vt->getPosition(next, lead, outPosition, outVelocity);
    } else {
        GetRestPosition(self, lead, outPosition, outVelocity);
    }
    Vu0::Q(*outPosition) = Vu0::Add(Vu0::Q(*outPosition), Vu0::Q(self->pos));
    Vu0::Q(*outVelocity) = Vu0::Add(Vu0::Q(*outVelocity), Vu0::Q(self->velocity));
}

void GetOffsetRotation(StoredPoseSource* self, f32 lead, Mat3* outRotation, Vec4* outSpin)
{
    PoseSource* next = FindNextGivingSource(self, POSE_SOURCE_PART_ROTATION);
    if (next) {
        next->vt->getRotation(next, lead, outRotation, outSpin);
    } else {
        GetRestRotation(self, lead, outRotation, outSpin);
    }
    MulRotationInto(outRotation, self->rot, *outRotation);
    Vu0::Q(*outSpin) = Vu0::Add(Vu0::RotateVecRows(self->rot, Vu0::Q(*outSpin)), Vu0::Q(self->spin));
}

// An offset source has no twist of its own to add.
void GetOffsetChainTwist(PoseSource* self, f32* outTwist, f32* outRate)
{
    PoseSource* next = FindNextGivingSource(self, POSE_SOURCE_PART_ROTATION);
    if (next) {
        next->vt->getChainTwist(next, outTwist, outRate);
    } else {
        GetRestChainTwist(self, outTwist, outRate);
    }
}

void GetOffsetScaleMatrix(StoredPoseSource* self, Mat3* out)
{
    Mat3 base;
    PoseSource* next = FindNextGivingSource(self, POSE_SOURCE_PART_SCALE);
    if (next) {
        next->vt->getScaleMatrix(next, &base);
    } else {
        GetIdentityScaleMatrix(NULL, &base);
    }
    *out = MulRotation(self->scale, base);
}

// An offset source does not offset morph weights: the weight is 0.
f32 GetOffsetMorphWeight(PoseSource* self, s32 channel)
{
    return 0.0f;
}

void InitVelocityAimPoseSource(VelocityAimPoseSource* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    self->tiltScale = 1.0f;
    self->sampleTime = 0.25f;
}

// The gravity an object is under, a collider's own or the world's, turned round.
static inline Vu0::Vec GetOppositeOfGravity(PlacedObject* owner)
{
    if ((owner->desc->flags & CLASS_FLAG_COLLIDER) != 0) {
        return Vu0::Negate(Vu0::Vec::Of(((Collider*)owner)->gravity));
    }
    return Vu0::Negate(Vu0::Vec::Of(owner->world->gravity));
}

// Turns the owner's x axis along its velocity and its z axis up, against gravity, and tilts it toward the
// acceleration its position source is about to give it, as a rider leans into a turn.
// Bug: only a track's position curve takes a null position; any other position source writes to address 0.
void GetVelocityAimRotation(VelocityAimPoseSource* self, f32 lead, Mat3* outRotation, Vec4* outSpin)
{
    Vec4 up;
    Vec4 aheadVelocity;
    PlacedObject* owner = self->owner;
    PoseSource* source = owner->positionSource;
    Vu0::Set(up, GetOppositeOfGravity(owner));
    if (source && self->sampleTime != 0.0f && self->tiltScale != 0.0f) {
        source->vt->getPosition(source, self->sampleTime, NULL, &aheadVelocity);
        u128 tilt = Vu0::LoadScalar(self->tiltScale);
        Vu0::Q(up) = Vu0::MulAddX(Vu0::Q(up), Vu0::DivX(Vu0::Sub(Vu0::Q(aheadVelocity), Vu0::Q(owner->velocity)),
                                                        Vu0::LoadScalar(self->sampleTime)), tilt);
    }
    BuildBasisFromXAndZHint(&owner->velocity, &up, outRotation);
    *outSpin = g_zeroVector;
}

void ReleaseTrackPoseSource(TrackPoseSource* self, s32 flags)
{
    AnimationPlayer* player = self->player;
    RemoveFromList(&player->followers, self);
    if (player->driven == self) {
        player->driven = NULL;
    }
    ReleasePoseSource(self, flags);
}

void CopyTrackPoseSource(TrackPoseSource* self, PoseSource* src)
{
    AnimationPlayer* savedPlayer = self->player;
    TrackPoseSourceLink savedLink = self->playerLink;
    CopyPoseSource(self, src);
    self->playerLink = savedLink;
    self->player = savedPlayer;
}

// The track of the animation a track source reads.
static inline AnimationTrack* GetTrack(TrackPoseSource* self)
{
    return &self->player->anim->tracks[self->trackIndex];
}

// The time a player will be at lead seconds ahead, with its end mode applied.
static inline void GetPlayerTimeAhead(AnimationPlayer* player, f32 lead, f32* sampleTime)
{
    if (lead != 0.0f) {
        f32 sampleSpeed = player->speed;
        *sampleTime = player->time + lead * sampleSpeed;
        ApplyAnimationLoopMode(player, sampleTime, &sampleSpeed);
    } else {
        *sampleTime = player->time;
    }
}

// Moves the time a track is sampled at on to when the source's timed blend ends: it arrives at the pose the track
// will have by then.
static inline void SkipToBlendEnd(PoseSource* self, AnimationPlayer* player, f32* sampleTime)
{
    f32 remaining = self->endTime - g_gameClock.time - player->delay;
    if (remaining > 0.0f) {
        *sampleTime += remaining * player->speed;
    }
}

void GetTrackPosition(TrackPoseSource* self, f32 lead, Vec4* outPosition, Vec4* outVelocity)
{
    AnimationPlayer* player = self->player;
    AnimationTrack* track = GetTrack(self);
    if (track->pos) {
        f32 sampleTime;
        GetPlayerTimeAhead(player, lead, &sampleTime);
        if (self->positionMode == POSE_SOURCE_MODE_TIMED_BLEND) {
            SkipToBlendEnd(self, player, &sampleTime);
        }
        track->pos->vt->evaluate(track->pos, self->owner, sampleTime, player->speed, 0, outPosition, outVelocity);
    } else {
        GetRestPosition(self, lead, outPosition, outVelocity);
    }
}

void GetTrackRotation(TrackPoseSource* self, f32 lead, Mat3* outRotation, Vec4* outSpin)
{
    PlacedObject* owner = self->owner;
    AnimationPlayer* player = self->player;
    AnimationTrack* track = GetTrack(self);
    if (track->rot) {
        f32 sampleTime;
        GetPlayerTimeAhead(player, lead, &sampleTime);
        if (self->rotationMode == POSE_SOURCE_MODE_TIMED_BLEND) {
            SkipToBlendEnd(self, player, &sampleTime);
        }
        track->rot->vt->evaluate(track->rot, owner, sampleTime, player->speed, 0, outRotation, outSpin);
    } else {
        GetRestRotation(self, lead, outRotation, outSpin);
    }
}

void GetTrackChainTwist(TrackPoseSource* self, f32* outTwist, f32* outRate)
{
    PlacedObject* owner = self->owner;
    AnimationPlayer* player = self->player;
    AnimationTrack* track = GetTrack(self);
    ScalarCurve* curve = track->chainTwist;
    if (curve) {
        curve->vt->evaluate(curve, owner, player->time, player->speed, 0, outTwist, outRate);
    } else {
        GetRestChainTwist(self, outTwist, outRate);
    }
}

void GetTrackScaleMatrix(TrackPoseSource* self, Mat3* out)
{
    PlacedObject* owner = self->owner;
    AnimationPlayer* player = self->player;
    AnimationTrack* track = GetTrack(self);
    ScaleCurve* curve = track->scale;
    if (curve) {
        curve->vt->evaluate(curve, owner, player->time, 0, out);
    } else {
        GetIdentityScaleMatrix(self, out);
    }
}

f32 GetTrackMorphWeight(TrackPoseSource* self, s32 channel)
{
    AnimationPlayer* player = self->player;
    AnimationTrack* track = GetTrack(self);
    ScalarCurve* curve = track->morphs[channel];
    f32 weight;
    curve->vt->evaluate(curve, self->owner, player->time, player->speed, 0, &weight, NULL);
    return weight;
}
