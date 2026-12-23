// SPDX-License-Identifier: CC0-1.0
// The pose source that aims an object at a target (TargetAimPoseSource).
#include "common.h"
#include "controllable.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/pose_source.h"
#include "functions/controllable.h"
#include "pose_source.h"
#include "placed_object.h"
#include "value_range.h"
#include "vu0.h"
#include "functions/vector_math.h"
#include "math_constants.h"
#include "functions/global_tables.h"
#include "functions/target_aim_pose_source.h"
#include "object_finder.h"

PaddedQuadratic g_defaultAimYawCurve = { { 0.0f, 1.0f, 0.0f } };
ValueRange g_defaultAimYawLimits = { -F32_MAX, F32_MAX };
PaddedQuadratic g_defaultAimPitchCurve = { { 0.0f, 1.0f, 0.0f } };
ValueRange g_defaultAimPitchLimits = { -1.0f, 1.0f };

// Sets the pose source up without a target. Its aim will point straight at one, with no limits on the yaw.
void InitTargetAimPoseSource(TargetAimPoseSource* self, PlacedObject* owner)
{
    InitPoseSource(self, owner);
    self->targetId = OBJECT_ID_NONE;
    self->aimRange = 800.0f;
    self->yaw.curve = g_defaultAimYawCurve;
    self->yaw.limits = g_defaultAimYawLimits;
    self->pitch.curve = g_defaultAimPitchCurve;
    self->pitch.limits = g_defaultAimPitchLimits;
    self->nearKey = 1;
    self->farKey = -1;
}

// Sets the object to aim at and the point on it, in its own frame. With no object, or the one the player
// controls, the aim follows whatever the player controls.
void AssignAimTarget(TargetAimPoseSource* self, BaseObject* object, const Vec4* point)
{
    if (!object || object == GetActiveControllable()) {
        self->hasTarget = 0;
        self->target = NULL;
        self->point = g_zeroVector;
    } else {
        self->target = object;
        self->hasTarget = 1;
        self->point = *point;
    }
}

// Returns what it aims at: the target set, or else what the player controls.
PlacedObject* ResolveAimTarget(TargetAimPoseSource* self)
{
    if (self->hasTarget == 0) {
        return GetActiveControllable();
    }
    return (PlacedObject*)self->target;
}

// Takes its near key while the target is within its aim range, and its far key beyond. A target in range also
// keeps the owner awake, and a new key has the owner's pose sources sorted again.
void SwitchAimByTargetDistance(TargetAimPoseSource* self, f32 dt)
{
    PlacedObject* owner = self->owner;
    PlacedObject* target = ResolveAimTarget(self);
    if (target) {
        u128 offset = Vu0::Sub(Vu0::Q(owner->worldPos), Vu0::Q(target->worldPos));
        s32 key;
        if (self->aimRange * self->aimRange < Vu0::ToFpuFloat(Vu0::Dot(offset, offset))) {
            key = self->farKey;
        } else {
            key = self->nearKey;
            ResetRootRestFrames(owner);
        }
        if (key != self->key) {
            self->key = key;
            SortPoseSources(self->owner);
        }
    }
}

// Finds the rotation that aims the owner at where the target will be dt seconds from now, each angle through its
// curve and limits. A held aim keeps the owner's rotation; a target out of range turns it back to
// its initial one. It only turns the owner: the offset is zero.
void GetAimRotation(TargetAimPoseSource* self, f32 dt, Mat3* rot, Vec4* offset)
{
    Vec4 pos;
    Vec4 toTarget;
    Mat3 targetRot;
    f32 yaw;
    f32 pitch;
    PlacedObject* owner = self->owner;
    *offset = g_zeroVector;
    if (self->hold != 0) {
        *rot = owner->rot;
        return;
    }
    // The aimed point, in the owner's parent's frame.
    ComputeObjectFrameAhead(ResolveAimTarget(self), NULL, dt, &pos, &targetRot, NULL, NULL);
    Vu0::Q(pos) = Vu0::Add(Vu0::Rotate(targetRot, Vu0::Q(self->point)), Vu0::Q(pos));
    TransformPointBetweenFrames(NULL, self->owner->parent, &pos, &pos);
    Vu0::Set(toTarget, Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(self->owner->pos)));
    if (self->aimRange < Vu0::ToFloat(Vu0::Length(Vu0::Vec::Of(toTarget)))) {
        *rot = owner->initialRot;
        return;
    }
    ConvertVectorToWrappedAngles(&toTarget, &yaw, &pitch);
    yaw = self->yaw.Apply(yaw);
    pitch = self->pitch.Apply(pitch);
    BuildYawPitchMatrix(yaw, pitch, rot);
}
