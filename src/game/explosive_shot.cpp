// SPDX-License-Identifier: CC0-1.0
// The shots that explode where they hit (ExplosiveShot, explosive.h), and the two that are steered on their
// way (SteeredShot): the straight shot keeps its velocity, the homing shot flies a curve into its target.
#include "common.h"
#include "explosive.h"
#include "faded_transform.h"
#include "level_data_ids.h"
#include "object_link.h"
#include "object_motion.h"
#include "pose_source.h"
#include "scalar_math.h"
#include "vector_tests.h"
#include "vu0.h"
#include "world.h"
#include "functions/base_object.h"
#include "functions/collider.h"
#include "functions/collider_span.h"
#include "functions/curve_segment.h"
#include "functions/explosive.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "functions/object_class.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/explosive_shot.h"

ObjectLink g_explosiveShotLinks[] = { { OBJECT_LINK_OPTIONAL, EXPLOSIVE_SHOT_CLIP, offsetof(ExplosiveShot, animation) } };
f32 g_homingShotLookahead = 0.5f;

// ExplosiveShot's init method: it faces the way it flies.
void InitExplosiveShot(ExplosiveShot* self)
{
    InitExplosive(self);
    self->facesVelocity = 1;
}

// Its load method: loads the explosive, resolves its links and keeps it active, however far the camera is.
void LoadExplosiveShot(ExplosiveShot* self, BufferedStream* stream)
{
    LoadExplosive(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_explosiveShotLinks), g_explosiveShotLinks);
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
}

// Its unregister method: unregisters the collider and stops its animation.
void UnregisterExplosiveShot(ExplosiveShot* self)
{
    UnregisterCollider(self);
    if (self->animationPlayer) {
        StopAnimationPlayer(self->animationPlayer);
        self->animationPlayer = NULL;
    }
}

// Its move method: turns it to its velocity, then moves it as a collider, without its pose sources.
void MoveExplosiveShot(ExplosiveShot* self, f32 dt, s32 parentMoved)
{
    if (self->facesVelocity != 0) {
        BuildBasisFromX(&self->velocity, &self->rot);
    }
    PoseSource* savedPosition = self->positionSource;
    PoseSource* savedOrientation = self->rotationSource;
    self->positionSource = NULL;
    self->rotationSource = NULL;
    MoveCollider(self, dt, parentMoved);
    self->positionSource = savedPosition;
    self->rotationSource = savedOrientation;
}

// Its launch method: takes the object and the point on it to fly to, starts its animation and turns
// it to its velocity.
void LaunchExplosiveShot(ExplosiveShot* self, PlacedObject* anchor, Vec4* offset)
{
    self->anchorObject = anchor;
    self->anchorOffset = *offset;
    if (self->animation) {
        CreateAnimationPlayerForObject(self->animation, self, 0.0f, 1.0f, 0, &self->animationPlayer);
    }
    if (self->facesVelocity != 0 && !IsVectorNegligible(Vu0::Q(self->velocity), 0.0001f)) {
        Mat3 facing;
        BuildBasisFromX(&self->velocity, &facing);
        self->descriptor()->setRotation(self, &facing);
    }
}

// Its draw method: draws it and its children where it is, moved and turned by its pose sources, unless it
// is hidden.
void DrawExplosiveShotTree(ExplosiveShot* self, Camera* camera, FadedTransform* parentTransform)
{
    Vec4 position;
    Vec4 positionVector;
    Vec4 rotationVector;
    Mat3 rotation;
    Mat4A sourceTransform;
    FadedTransform objectTransform;

    if (self->flags & PLACED_FLAG_HIDDEN) {
        return;
    }
    if (!self->positionSource && !self->rotationSource) {
        DrawPlacedObjectTree(self, camera, parentTransform);
        return;
    }
    if (self->positionSource) {
        self->positionSource->vt->getPosition(self->positionSource, 0.0f, &position, &positionVector);
    } else {
        position = g_zeroVector;
    }
    if (self->rotationSource) {
        self->rotationSource->vt->getRotation(self->rotationSource, 0.0f, &rotation, &rotationVector);
    } else {
        rotation = g_identityMatrix;
    }
    BuildPlacedObjectTransform(self, parentTransform, &objectTransform);
    BuildMatrixFromRotationAndTranslation(&position, &rotation, &sourceTransform);
    objectTransform.matrix = MultiplyMatrices(objectTransform.matrix, sourceTransform);
    DrawPlacedObjectTree(self, camera, &objectTransform);
}

// Its contact-ignore method: returns whether the shot passes through an object: its launcher, one of its
// ignored ids or kinds, or whatever any collider ignores.
s32 TestExplosiveShotIgnoresContact(ExplosiveShot* self, Collider* other)
{
    if (other == self->launcher) {
        return 1;
    }
    for (s32 i = 0; i < self->ignoredIdCount; i++) {
        if (MatchesObjectId(other, self->ignoredIds[i]) != 0) {
            return 1;
        }
    }
    for (s32 j = 0; j < self->ignoredKindCount; j++) {
        if (IsObjectOfKind(other, self->ignoredKinds[j])) {
            return 1;
        }
    }
    return TestCollidersIgnoreContact(self, other);
}

// Has the shot pass through the objects of an id (SHOT_IGNORED_ID_CAPACITY ids at most).
void AddShotIgnoredId(ExplosiveShot* self, s32 id)
{
    if ((u32)self->ignoredIdCount < SHOT_IGNORED_ID_CAPACITY) {
        self->ignoredIds[self->ignoredIdCount++] = id;
    }
}

// Has the shot pass through the objects of a kind (SHOT_IGNORED_KIND_CAPACITY kinds at most).
void AddShotIgnoredKind(ExplosiveShot* self, s32 kind)
{
    if ((u32)self->ignoredKindCount < SHOT_IGNORED_KIND_CAPACITY) {
        self->ignoredKinds[self->ignoredKindCount++] = kind;
    }
}

// The straight shot's init method: an explosive shot without gravity.
void InitStraightShot(ExplosiveShot* self)
{
    InitExplosiveShot(self);
    self->gravity = g_zeroVector;
}

// The straight shot's launch method: launches it and has it keep its direction at glideSpeed (along X
// when it has none).
void LaunchStraightShot(SteeredShot* self, PlacedObject* anchor, Vec4* offset)
{
    LaunchExplosiveShot(self, anchor, offset);
    u128 speed = Vu0::LoadScalar(self->glideSpeed);
    Vu0::Q(self->goalVelocity) = Vu0::MulX(Vu0::NormalizeOr(Vu0::Q(self->velocity), Vu0::Q(g_unitXVector)), speed);
}

// The straight shot's step method: steps the collider, then pulls it back to the velocity it keeps
// with an acceleration of maxAcceleration at most.
void StepStraightShot(SteeredShot* self, f32 dt)
{
    Vec4 accel;
    StepCollider(self, dt);
    Vu0::Q(accel) = Vu0::DivX(Vu0::Sub(Vu0::Q(self->goalVelocity), Vu0::Q(self->velocity)), Vu0::Scalar(dt));
    ClampVectorLength(&accel, &accel, self->maxAcceleration);
    AddColliderForce(self, &accel);
}

// The homing shot's launch method: launches it and sets when it reaches its target: flightTime seconds
// from now when that is positive, otherwise as soon as it can without arriving faster than maxAcceleration,
// used as a speed here, four seconds from now at most.
void LaunchHomingShot(SteeredShot* self, PlacedObject* anchor, Vec4* offset)
{
    Mat3 rot;
    Vec4 halfBack;
    Vec4 reach;
    Vec4 pos;
    ColliderSpan hit;
    LaunchExplosiveShot(self, anchor, offset);
    f32 flightTime = self->flightTime;
    if (flightTime > 0.0f) {
        self->arrivalTime = g_gameClock.time + flightTime;
    } else {
        // Where the anchor point will be a moment from now.
        ComputeObjectFrameAhead(self->anchorObject, NULL, g_homingShotLookahead, &pos, &rot, NULL, NULL);
        Vu0::Q(pos) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(self->anchorOffset)), Vu0::Q(pos));
        // One over the trip's time: the largest at which the velocity it arrives with (MoveHomingShot), 1.5 times
        // the gap over the time less half the velocity now, is within maxAcceleration; a quarter at least.
        Vu0::Q(halfBack) = Vu0::MulX(Vu0::Q(self->velocity), Vu0::Scalar(-0.5f));
        ClampVectorLength(&halfBack, &halfBack, self->maxAcceleration * 0.75f);
        Vu0::Q(reach) = Vu0::MulAddX(Vu0::Q(halfBack), Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->pos)), Vu0::Scalar(1.5f));
        FindSegmentSphereSpan(&g_zeroVector, &halfBack, &reach, self->maxAcceleration, 1, &hit);
        f32 rate = Greater(hit.time[1], 0.25f);
        self->arrivalTime = g_gameClock.time + 1.0f / rate;
    }
}

// The homing shot's move method: until its arrival time it follows a Hermite curve to where its target
// will be a moment ahead, afterwards it coasts. It faces its velocity and banks into its turns.
// Then moves its children, and recomputes its frame unless its parent moved (parentMoved) and will do it.
void MoveHomingShot(SteeredShot* self, f32 dt, s32 parentMoved)
{
    Vec4 accel;
    if (g_gameClock.time < self->arrivalTime) {
        // Until arrival: a Hermite step toward the anchor's point a moment ahead, arriving with
        // the goal velocity (or one from the remaining gap when none is set).
        Vec4 pos;
        Vec4 vel;
        Mat3 rot;
        f32 remain = self->arrivalTime - g_gameClock.time + dt;
        ComputeObjectFrameAhead(self->anchorObject, NULL, MinF(g_homingShotLookahead, remain), &pos, &rot,
                                 NULL, NULL);
        Vu0::Q(pos) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(self->anchorOffset)), Vu0::Q(pos));
        if (IsVectorNegligible(Vu0::Q(self->goalVelocity), 0.0001f)) {
            Vu0::Q(vel) = Vu0::MulXSum(Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->pos)), Vu0::Scalar(1.5f / remain),
                                       Vu0::Q(self->velocity), Vu0::Scalar(-0.5f));
        } else {
            vel = self->goalVelocity;
        }
        Vec4 outPos;
        Vec4 outVel;
        EvaluateHermiteVectorSegment(remain, dt, 1.0f, &self->pos, &self->velocity, &pos, &vel, &outPos,
                                     &outVel, &accel);
        self->pos = outPos;
        self->velocity = outVel;
    } else {
        accel = g_zeroVector;
        Vu0::Q(self->pos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(dt));
    }
    // Face the velocity, banked by the sideways part of the acceleration against gravity.
    if (self->facesVelocity != 0 && !IsVectorNegligible(Vu0::Q(self->velocity), 0.0001f)) {
        Vec4 dir;
        Vec4 upHint;
        Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Q(self->velocity), Vu0::Q(g_unitXVector)));
        SplitVectorAlongAxis(&accel, &self->rot.r[0], NULL, &upHint);
        u128 upFromGravity = Vu0::Scalar(-1.0f);
        u128 gravity = Vu0::Q(g_currentWorld->gravity);
        Vu0::Q(upHint) = Vu0::MulXSum(gravity, upFromGravity, Vu0::Q(upHint), Vu0::LoadScalar(self->bankScale));
        BuildBasisFromXAndZHint(&self->velocity, &upHint, &self->rot);
    }
    MoveChildrenOfObject(self, dt, parentMoved);
}
