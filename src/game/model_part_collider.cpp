// SPDX-License-Identifier: CC0-1.0
// The file from 0x18F988 to 0x18FEF8 (its .rodata from 0x24B5E0, its .data from 0x269B50): the
// contactless collider's set-up (class 0x49) and the model part collider's draw (class 0x04,
// QueueModelPartDraws), each its class's one own method; the draw streams the object's model
// parts through the scratchpad and queues a draw for each part the camera sees. Its start is an
// exact edge (movie_player.cpp's end, that file's _GLOBAL_$I$). Its end is a choice: retail
// shows no file edge between it and the seeking agent, whose .rodata and .data run on with no
// padding of a file's own and no static initializer, so they could be one file. This file's last
// data (g_pointFadeRamp, the jump table at 0x24B5F0) is read by QueueModelPartDraws, which ends at
// 0x18FEF8, and the seeking agent's first (g_seekingAgentStartLinks) by StartSeekingAgent at
// 0x18FF28, so the cut could lie at 0x18FEF8 or 0x18FF28; it is at 0x18FEF8, InitSeekingAgent,
// where class 0x0E's methods begin (matching/docs/AGENT_WORKFLOW.md, "Finding and proving a
// file"). Its name is ours, after the class whose method is most of its code.
#include "common.h"
#include "game_clock.h"
#include "contactless_collider.h"
#include "globals.h"
#include "model_part.h"
#include "functions/collider.h"
#include "functions/group_marker.h"
#include "functions/matrix.h"
#include "functions/object_properties.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/math_helpers.h"
#include "object_event.h"
#include "dma_channel.h"
#include "math_constants.h"

// One of the two scratchpad transfer buffers (object_properties.cpp): the blocks StartToSprChain sent.
#include "spr_block.h"

// The request queued for a part: the part drawer, the depth and group, the transform and the
// fades, the part's center, the object and the part.
struct __attribute__((aligned(16))) PartRequest {
    void* callback;         // 0x00: DrawModelPart
    f32 depth;              // 0x04
    s32 group;              // 0x08: the part's, 0xD or 0xE while it fades
    u8 pad0C[4];
    Mat4A m;                // 0x10
    f32 outerFade;          // 0x50: as ModelPartRequest::block.outerFade
    f32 alpha;              // 0x54: as ModelPartRequest::block.innerFade
    u8 pad58[8];
    Vec4 at;                // 0x60
    PlacedObject* owner;    // 0x70
    void* state;            // 0x74: the owner's record at +0x22C
    ModelPart* part;        // 0x78
    ModelPartState* partState; // 0x7C
};

extern "C" s32 WaitDmaChannel(DmaChannel* ch, s32 mode, s32 timeout);
s32 ComputeCameraDistanceFade(Camera* self, u128 d, f32* fade, f32 radius, f32 distance);
Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);

f32 g_pointFadeRamp[4] = { 2.0f, 0.0f, 0.1f, 0.0f };

// Initializes the collider, sets flag bit 43 of its flags and its anchors (3, 0, 3, 0).
void InitContactlessCollider(ContactlessCollider* self)
{
    InitCollider(self);
    self->colliderFlags |= COLLIDER_FLAG_PART_UNTOUCHABLE;
    SetColliderAnchors(self, 3, 0, 3, 0);
}

// The parts streamed into the scratchpad at a time: 0x34 parts (0x16C0 bytes) and their states
// (0x820 bytes) fill one block of each of the two transfer buffers.
#define PART_BLOCK_COUNT 0x34

// The deferred-request groups a part fading out is moved to: the see-through groups drawn after the
// solid ones [inference: 0xD for the parts drawn as surfaces (kinds 3, 4, 7, 8), 0xE for kinds 5 and 9].
#define PART_GROUP_FADING 0xD
#define PART_GROUP_FADING_ALT 0xE

// A part's sort distance that asks for its distance to the camera instead.
#define PART_DIST_FROM_CAMERA F32_MAX

// Queues a draw request (DrawModelPart) for each model part of the object that the camera can see,
// without the per-part masks of QueuePlacedObjectModelParts: the parts and their states are
// streamed through the scratchpad in blocks of PART_BLOCK_COUNT, each part is culled against the
// camera planes and gets its distance fades. Runs from the object's draw, as its slot 38; the
// transform that slot is given goes unread: the parts are drawn in the object's own frame
// (worldPos, worldRot) at their stored positions.
void QueueModelPartDraws(PlacedObject* self, Camera* cam, ScaledTransform* unused)
{
    PartRequest request;
    s32 blockStart = 0;
    s32 blockCount;
    u32 views = cam->areaMask;
    FillMemory(&request, 0, sizeof(PartRequest));
    blockCount = PART_BLOCK_COUNT;
    request.callback = (void*)DrawModelPart;
    request.state = self->model;
    request.owner = self;
    BuildMatrixFromRotationAndTranslation(&self->worldPos, &self->worldRot, &request.m);
    if (self->drawPartCount < PART_BLOCK_COUNT) {
        blockCount = self->drawPartCount;
    }
    StartToSprChain(blockCount * sizeof(ModelPart), self->drawParts, blockCount * sizeof(ModelPartState), self->partStates, 0, 0);
    // Each block: wait for it in the scratchpad and start fetching the next one meanwhile.
    while (blockStart < self->drawPartCount) {
        WaitDmaChannel(g_toSprChannel, 0, 0);
        s32 nextStart = blockStart + blockCount;
        g_sprTransferIndex = 1 - g_sprTransferIndex;
        g_sprTransfers[g_sprTransferIndex].state = 2;
        s32 rest = self->drawPartCount - nextStart;
        s32 nextCount = PART_BLOCK_COUNT;
        if (rest < PART_BLOCK_COUNT) {
            nextCount = rest;
        }
        StartToSprChain(nextCount * sizeof(ModelPart), self->drawParts + nextStart,
                        nextCount * sizeof(ModelPartState), (ModelPartState*)self->partStates + nextStart, 0, 0);
        ModelPart* parts = (ModelPart*)SprBlock::Of(0);
        ModelPartState* states = (ModelPartState*)SprBlock::Of(1);
        // Each part this view can see: inside the camera planes and not faded out.
        for (s32 j = 0; j < blockCount; j++) {
            ModelPartState* state = &states[j];
            if ((state->mask & views) != views) {
                continue;
            }
            ModelPart* part = &parts[j];
            u128 ones = Vu0::Ones();
            u128 toPart = Vu0::Sub(Vu0::Q(part->pos), Vu0::Q(cam->position));
            f32 radius = part->radius;
            u32 outside = Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), toPart, ones, Vu0::Scalar(radius)) ^ 0xF0;
            if (outside != 0) {
                continue;
            }
            if (!ComputeCameraDistanceFade(cam, toPart, &request.outerFade, radius, part->outerFadeDistance)) {
                continue;
            }
            if (part->noutlines != 0) {
                if (part->innerFadeDistance < part->outerFadeDistance) {
                    if (!ComputeCameraDistanceFade(cam, toPart, &request.alpha, part->radius, part->innerFadeDistance)) {
                        request.alpha = 0.0f;
                    }
                } else {
                    request.alpha = 1.0f;
                }
            }
            // The part's own fade: toward half until state->until, then back to full; the new value
            // also goes back to the part's state in main memory.
            f32 target = 1.0f;
            if (g_gameClock.elapsed < state->until) {
                target = 0.5f;
            }
            if (target != state->fade) {
                ModelPartState* home = self->partStates + (j + blockStart);
                f32 fade = ApproachValueWithRamp(state->fade, target, g_gameClock.dt, (RampProfile*)g_pointFadeRamp, 0);
                state->fade = fade;
                home->fade = fade;
            }
            request.outerFade *= state->fade;
            if (request.outerFade <= 0.0f) {
                continue;
            }
            request.part = self->drawParts + (j + blockStart);
            request.partState = (ModelPartState*)self->partStates + (j + blockStart);
            request.at = part->pos;
            if (part->dist != PART_DIST_FROM_CAMERA) {
                request.depth = part->dist;
            } else {
                request.depth = Vu0::ToFloat(Vu0::Dot(toPart, toPart));
            }
            // A part fading out draws with the see-through groups.
            request.group = part->kind;
            request.alpha *= request.outerFade;
            if (request.outerFade < 1.0f) {
                switch (request.group) {
                case 3:
                case 4:
                case 7:
                case 8:
                    request.group = PART_GROUP_FADING;
                    break;
                case 5:
                case 9:
                    request.group = PART_GROUP_FADING_ALT;
                    break;
                }
            }
            if (part->animator != 0) {
                AnimFollow adjust = part->animator->methods->followObject;
                if (adjust != 0) {
                    adjust(part->animator, self, &request);
                }
            }
            if (part->matrix != 0) {
                request.m = MultiplyMatrices(request.m, *part->matrix);
            }
            if (part->cameraFacing != 0) {
                BuildCameraFacingMatrix(self, cam, part->cameraFacing, (f32*)&request.at, &request.m);
            }
            QueueDeferredRequest((DeferredRequest*)&request);
            // A part that changed the matrix leaves it as the identity for the parts after it.
            if (part->matrix != 0 || part->cameraFacing != 0) {
                request.m = g_identityMatrix4.m;
            }
        }
        blockStart = nextStart;
        blockCount = nextCount;
    }
}
