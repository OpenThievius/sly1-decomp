// SPDX-License-Identifier: CC0-1.0
// The contactless collider (ContactlessCollider) and the drawing of the model part collider, the static
// scenery (CLASS_MODEL_PART_COLLIDER).
#include "common.h"
#include "game_clock.h"
#include "contactless_collider.h"
#include "placed_object.h"
#include "collider.h"
#include "shapes.h"
#include "ramp_profile.h"
#include "scalar_math.h"
#include "camera.h"
#include "model_part.h"
#include "material.h"
#include "functions/collider.h"
#include "draw_requests.h"
#include "functions/draw_requests.h"
#include "functions/matrix.h"
#include "functions/spr_transfer.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/math_helpers.h"
#include "dma_channel.h"
#include "math_constants.h"
#include "model_part_request.h"

#include "spr_block.h"
#include "functions/camera.h"
#include "functions/dma.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "functions/packet_writer.h"

// How fast a part fades to half and back (FadeCameraObstructingParts).
RampProfile g_partFadeRamp = { 2.0f, 0.0f, 0.1f, 0.0f };

// The contactless collider's init method.
void InitContactlessCollider(ContactlessCollider* self)
{
    InitCollider(self);
    self->partUntouchable = 1;
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
}

// Sets how far a part's outlines are faded in, by its distance from the camera. Those with no shorter range than the
// part itself are not faded.
static inline void SetOutlineFade(Camera* camera, const ModelPart* part, u128 toPart, ModelPartRequest* request)
{
    if (part->innerFadeDistance < part->outerFadeDistance) {
        if (!ComputeCameraDistanceFade(camera, toPart, &request->transform.innerFade, part->radius,
                                       part->innerFadeDistance)) {
            request->transform.innerFade = 0.0f;
        }
    } else {
        request->transform.innerFade = 1.0f;
    }
}

// The parts streamed through the scratchpad at a time, which with their states nearly fill half of it.
#define PART_BLOCK_COUNT 52

// The model part collider's queue-model-parts method: queues a draw for each part the camera sees. A level's
// scenery has many parts, so they are streamed through the scratchpad, a block being culled while the
// next one comes in. The parts' positions are taken as the world's, as if the object stood at the origin; the
// transform is not used.
void QueueModelPartDraws(PlacedObject* self, Camera* cam, FadedTransform* transform)
{
    ModelPartRequest request;
    s32 blockCount;
    u32 views = cam->areaMask;
    FillMemory(&request, 0, sizeof(ModelPartRequest));
    request.callback = DrawModelPart;
    request.model = &self->model;
    request.obj = self;
    BuildMatrixFromRotationAndTranslation(&self->worldPos, &self->worldRot, &request.transform.matrix);
    blockCount = MinInt(self->model.partCount, PART_BLOCK_COUNT);
    StartToSprChain(blockCount * sizeof(ModelPart), self->model.parts, blockCount * sizeof(ModelPartState),
                    self->model.partStates, 0, 0);
    s32 blockStart = 0;
    while (blockStart < self->model.partCount) {
        TakeSentSprTransfer();
        s32 nextStart = blockStart + blockCount;
        s32 nextCount = MinInt(self->model.partCount - nextStart, PART_BLOCK_COUNT);
        StartToSprChain(nextCount * sizeof(ModelPart), &self->model.parts[nextStart],
                        nextCount * sizeof(ModelPartState), &self->model.partStates[nextStart], 0, 0);
        ModelPart* parts = (ModelPart*)CurrentSprTransferAddress(0);
        ModelPartState* states = (ModelPartState*)CurrentSprTransferAddress(1);
        for (s32 j = 0; j < blockCount; j++) {
            ModelPartState* state = &states[j];
            if ((state->areaMask & views) != views) {
                continue;
            }
            ModelPart* part = &parts[j];
            u128 toPart = Vu0::Sub(Vu0::Q(part->pos), Vu0::Q(cam->position));
            f32 radius = part->radius;
            if (!IsSphereInFrustum(cam, toPart, radius)) {
                continue;
            }
            if (!ComputeCameraDistanceFade(cam, toPart, &request.transform.outerFade, radius, part->outerFadeDistance)) {
                continue;
            }
            if (part->outlineCount != 0) {
                SetOutlineFade(cam, part, toPart, &request);
            }
            // Half see-through while it is between the camera and its target. The state in the scratchpad
            // is a copy, so the fade is kept in the object's too.
            f32 target = g_gameClock.elapsed < state->fadeUntil ? 0.5f : 1.0f;
            if (target != state->fade) {
                ModelPartState* home = &self->model.partStates[j + blockStart];
                f32 fade = ApproachValueWithRamp(state->fade, target, g_gameClock.dt, &g_partFadeRamp.ramp, NULL);
                state->fade = fade;
                home->fade = fade;
            }
            request.transform.outerFade *= state->fade;
            if (request.transform.outerFade <= 0.0f) {
                continue;
            }
            request.part = &self->model.parts[j + blockStart];
            request.state = &self->model.partStates[j + blockStart];
            request.pos = part->pos;
            SetModelPartDepth(&request, part, toPart);
            // A part fading out is drawn with the see-through ones.
            request.group = part->drawGroup;
            request.transform.innerFade *= request.transform.outerFade;
            if (request.transform.outerFade < 1.0f) {
                switch (request.group) {
                case DRAW_GROUP_PARTS:
                case DRAW_GROUP_SORTED_PARTS:
                case DRAW_GROUP_PARTS_LATE:
                case DRAW_GROUP_SORTED_PARTS_LATE:
                    request.group = DRAW_GROUP_TRANSLUCENT;
                    break;
                case DRAW_GROUP_OUTLINES:
                case DRAW_GROUP_OUTLINES_LATE:
                    request.group = DRAW_GROUP_TRANSLUCENT_ALTERNATE;
                    break;
                }
            }
            CallFollowObject(part->animator, self, &request);
            if (part->matrix) {
                request.transform.matrix = MultiplyMatrices(request.transform.matrix, *part->matrix);
            }
            if (part->cameraFacing != 0) {
                BuildCameraFacingMatrix(self, cam, part->cameraFacing, &request.pos, &request.transform.matrix);
            }
            QueueDeferredRequest((DeferredRequest*)&request);
            // A matrix of its own or a turn to the camera is for this part only.
            if (part->matrix || part->cameraFacing != 0) {
                request.transform.matrix = g_identityMatrix4.m;
            }
        }
        blockStart = nextStart;
        blockCount = nextCount;
    }
}
