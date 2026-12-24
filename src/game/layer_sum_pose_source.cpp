// SPDX-License-Identifier: CC0-1.0
// The pose source that adds up the poses of the sources after it (LayerSumPoseSource, pose_source.h).
#include "common.h"
#include "placed_object.h"
#include "pose_source.h"
#include "list_iter.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "functions/matrix.h"
#include "functions/layer_sum_pose_source.h"
#include "functions/class_descriptors.h"
#include "functions/global_tables.h"

// Whether a pose source in this mode has a pose to add.
#define POSE_MODE_GIVES_POSE(mode) ((mode) != POSE_SOURCE_MODE_UNSET && (mode) != POSE_SOURCE_MODE_END_OF_CHAIN)

// The position of the owner t seconds from now: its initial one plus the offsets of the next count pose sources that
// have a position, and the sum of their velocities.
void SumLayerPositions(LayerSumPoseSource* self, f32 t, Vec4* pos, Vec4* vel)
{
    ListFrame frame;
    Vec4 sourcePos;
    Vec4 sourceVel;
    Vec4 offset;
    PlacedObject* owner = self->owner;
    *pos = owner->initialPos;
    *vel = g_zeroVector;
    PoseSource* source = self;
    s32 left = self->count;
    while (left > 0) {
        source = source->link.next;
        if (!source) {
            break;
        }
        // The owner's own pose counts, but adds nothing.
        if (POSE_MODE_GIVES_POSE(source->positionMode)) {
            if (source->vt != &g_restPoseSourceMethods) {
                source->vt->getPosition(source, t, &sourcePos, &sourceVel);
                Vu0::Q(offset) = Vu0::Sub(Vu0::Q(sourcePos), Vu0::Q(owner->initialPos));
                Vu0::Q(*pos) = Vu0::Add(Vu0::Q(*pos), Vu0::Q(offset));
                Vu0::Q(*vel) = Vu0::Add(Vu0::Q(*vel), Vu0::Q(sourceVel));
            }
            left--;
        }
    }
}

// The same for the rotation: the owner's initial one turned by each source's own turn, and the spin.
void SumLayerRotations(LayerSumPoseSource* self, f32 t, Mat3* outRot, Vec4* outSpin)
{
    ListFrame frame;
    Mat3 ownerRot;
    Mat3 sourceRot;
    Mat3 turn;
    Vec4 sourceSpin;
    PlacedObject* owner = self->owner;
    *outRot = owner->initialRot;
    *outSpin = g_zeroVector;
    owner->descriptor()->applyFrameOffsetToPose(owner, outRot, NULL);
    ownerRot = *outRot;
    PoseSource* source = self;
    s32 left = self->count;
    while (left > 0) {
        source = source->link.next;
        if (!source) {
            break;
        }
        if (POSE_MODE_GIVES_POSE(source->rotationMode)) {
            if (source->vt != &g_restPoseSourceMethods) {
                source->vt->getRotation(source, t, &sourceRot, &sourceSpin);
                ComputeTurnBetweenRotations(&ownerRot, &sourceRot, &turn);
                *outRot = MulRotation(turn, *outRot);
                Vu0::Q(*outSpin) = Vu0::Rotate(turn, Vu0::Q(*outSpin));
                Vu0::Q(*outSpin) = Vu0::Add(Vu0::Q(*outSpin), Vu0::Q(sourceSpin));
            }
            left--;
        }
    }
}
