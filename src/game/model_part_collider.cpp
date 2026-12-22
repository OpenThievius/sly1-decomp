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
#include "camera.h"
#include "model_part.h"
#include "cursor_animator.h"
#include "functions/collider.h"
#include "group_marker.h"
#include "functions/group_marker.h"
#include "functions/matrix.h"
#include "functions/object_properties.h"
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
RampProfile g_pointFadeRamp = { 2.0f, 0.0f, 0.1f, 0.0f };

// The contactless collider's init method.
void InitContactlessCollider(ContactlessCollider* self)
{
    InitCollider(self);
    self->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    SetColliderAnchors(self, ANCHOR_LOCKED, NULL, ANCHOR_LOCKED, NULL);
}

// The parts streamed through the scratchpad at a time, as many as fit half of it with their states.
#define PART_BLOCK_COUNT 52

// ModelPart::dist: sort the part by its distance from the camera.
#define PART_DIST_FROM_CAMERA F32_MAX

// The model part collider's queue-model-parts method: queues a draw for each part the camera sees. A level's
// scenery has many parts, so they are streamed through the scratchpad, a block being culled while the
// next one comes in. The scenery never moves: the transform is not used.
void QueueModelPartDraws(PlacedObject* self, Camera* cam, FadedTransform* transform)
{
    ModelPartRequest request;
    s32 blockStart = 0;
    s32 blockCount;
    u32 views = cam->areaMask;
    FillMemory(&request, 0, sizeof(ModelPartRequest));
    blockCount = PART_BLOCK_COUNT;
    request.fn = DrawModelPart;
    request.model = &self->model;
    request.obj = self;
    BuildMatrixFromRotationAndTranslation(&self->worldPos, &self->worldRot, &request.block.matrix);
    if (self->model.count < PART_BLOCK_COUNT) {
        blockCount = self->model.count;
    }
    StartToSprChain(blockCount * sizeof(ModelPart), self->model.parts, blockCount * sizeof(ModelPartState), self->model.partStates, 0, 0);
    while (blockStart < self->model.count) {
        WaitDmaChannel(g_toSprChannel, DMA_WAIT_BLOCK, 0);
        s32 nextStart = blockStart + blockCount;
        g_sprTransferIndex = 1 - g_sprTransferIndex;
        g_sprTransfers[g_sprTransferIndex].state = SPR_TRANSFER_WORKING;
        s32 rest = self->model.count - nextStart;
        s32 nextCount = PART_BLOCK_COUNT;
        if (rest < PART_BLOCK_COUNT) {
            nextCount = rest;
        }
        StartToSprChain(nextCount * sizeof(ModelPart), self->model.parts + nextStart,
                        nextCount * sizeof(ModelPartState), self->model.partStates + nextStart, 0, 0);
        ModelPart* parts = (ModelPart*)CurrentSprTransferAddress(0);
        ModelPartState* states = (ModelPartState*)CurrentSprTransferAddress(1);
        for (s32 j = 0; j < blockCount; j++) {
            ModelPartState* state = &states[j];
            if ((state->mask & views) != views) {
                continue;
            }
            ModelPart* part = &parts[j];
            u128 ones = Vu0::Ones();
            u128 toPart = Vu0::Sub(Vu0::Q(part->pos), Vu0::Q(cam->position));
            f32 radius = part->radius;
            u32 outside = Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), toPart, ones,
                                          Vu0::Scalar(radius)) ^ CAMERA_ALL_PLANES_INSIDE;
            if (outside) {
                continue;
            }
            if (!ComputeCameraDistanceFade(cam, toPart, &request.block.outerFade, radius, part->outerFadeDistance)) {
                continue;
            }
            if (part->noutlines != 0) {
                if (part->innerFadeDistance < part->outerFadeDistance) {
                    if (!ComputeCameraDistanceFade(cam, toPart, &request.block.innerFade, part->radius, part->innerFadeDistance)) {
                        request.block.innerFade = 0.0f;
                    }
                } else {
                    request.block.innerFade = 1.0f;
                }
            }
            // Half see-through while it is between the camera and its target. The state in the scratchpad
            // is a copy, so the fade is kept in the object's too
            f32 target = 1.0f;
            if (g_gameClock.elapsed < state->until) {
                target = 0.5f;
            }
            if (target != state->fade) {
                ModelPartState* home = self->model.partStates + (j + blockStart);
                f32 fade = ApproachValueWithRamp(state->fade, target, g_gameClock.dt, &g_pointFadeRamp.ramp, NULL);
                state->fade = fade;
                home->fade = fade;
            }
            request.block.outerFade *= state->fade;
            if (request.block.outerFade <= 0.0f) {
                continue;
            }
            request.part = self->model.parts + (j + blockStart);
            request.state = self->model.partStates + (j + blockStart);
            request.pos = part->pos;
            if (part->dist != PART_DIST_FROM_CAMERA) {
                request.dist = part->dist;
            } else {
                request.dist = Vu0::ToFloat(Vu0::Dot(toPart, toPart));
            }
            // A part fading out is drawn with the see-through ones
            request.kind = part->kind;
            request.block.innerFade *= request.block.outerFade;
            if (request.block.outerFade < 1.0f) {
                switch (request.kind) {
                case 3:
                case 4:
                case 7:
                case 8:
                    request.kind = DRAW_GROUP_TRANSLUCENT;
                    break;
                case 5:
                case 9:
                    request.kind = DRAW_GROUP_TRANSLUCENT_ALTERNATE;
                    break;
                }
            }
            if (part->animator) {
                MaterialAnimatorFollowFn adjust = part->animator->methods->followObject;
                if (adjust) {
                    adjust(part->animator, self, &request);
                }
            }
            if (part->matrix) {
                request.block.matrix = MultiplyMatrices(request.block.matrix, *part->matrix);
            }
            if (part->cameraFacing != 0) {
                BuildCameraFacingMatrix(self, cam, part->cameraFacing, &request.pos, &request.block.matrix);
            }
            QueueDeferredRequest((DeferredRequest*)&request);
            // Back to the scenery's own frame for the next part
            if (part->matrix || part->cameraFacing != 0) {
                request.block.matrix = g_identityMatrix4.m;
            }
        }
        blockStart = nextStart;
        blockCount = nextCount;
    }
}
