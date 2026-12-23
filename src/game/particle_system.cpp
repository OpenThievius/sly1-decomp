// SPDX-License-Identifier: CC0-1.0
// The particle systems (ParticleSystem, particle_system.h): their chunks of particles, their look, their
// particles' motion and their draw packets.
#include "common.h"
#include "game_clock.h"
#include "list_iter.h"
#include "list_walk.h"
#include "particle_system.h"
#include "effect_spawner.h"
#include "deferred_request.h"
#include "world.h"
#include "packet_writer.h"
#include "particle_chunk.h"
#include "camera.h"
#include "material.h"
#include "texture_set.h"
#include "vu0.h"
#include "placed_object.h"
#include "spr_transfer.h"
#include "functions/material.h"
#include "functions/base_object.h"
#include "functions/curve_segment.h"
#include "functions/effect_spawner.h"
#include "functions/draw_requests.h"
#include "draw_requests.h"
#include "functions/matrix.h"
#include "functions/object_properties.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/state_walker.h"
#include "functions/math_helpers.h"
#include "functions/vif_writer.h"
#include "vif_unpack.h"
#include "functions/particle_system.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/object_list.h"
#include "functions/packet_writer.h"
#include "spr_block.h"
#include "dma_channel.h"
#include "gs_registers.h"
#include "class_id.h"
#include "math_constants.h"
#include "functions/camera.h"
#include "functions/dma.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "functions/render_frame.h"
#include "functions/world.h"
#include "vu_programs.h"
#include "libm.h"
#include "scalar_math.h"

// The far fade distance a particle system starts with: never faded.
#define PARTICLE_FADE_DISTANCE_NONE 1e10f

// The view settings at PARTICLE_VU_VIEW.
struct ParticleViewParams {
    f32 scaleX;             // the projection's scales
    f32 scaleY;
    f32 stretchScale;       // ParticleSystem::stretchScale
    f32 time;
};

// ParticleDrawParams::flags.
enum ParticleDrawFlag {
    PARTICLE_DRAW_PAIRED_COLORS = 0x1,  // ParticleSystem::pairedColors
};

// The draw settings at PARTICLE_VU_DRAW.
struct ParticleDrawParams {
    s32 flags;              // ParticleDrawFlag bits
    s32 colorCount;
    s32 frameCount;         // texture frames
    f32 timeStep;           // the seconds a stretched particle's velocity is drawn over
};

// The particle microprograms' VU memory (quadword addresses, src/vu/particle_outline.vsm).
enum ParticleVuAddress {
    PARTICLE_VU_LAYOUT = 0x00,          // the particles' start, the output's start, the count
    PARTICLE_VU_OPACITY_CURVE = 0x01,   // the four quadratics of a particle's age
    PARTICLE_VU_SIZE_CURVE = 0x02,
    PARTICLE_VU_FRAME_CURVE = 0x03,
    PARTICLE_VU_COLOR_WEIGHT_CURVE = 0x04,
    PARTICLE_VU_VIEW = 0x05,            // ParticleViewParams
    PARTICLE_VU_DRAW = 0x06,            // ParticleDrawParams
    PARTICLE_VU_MATRIX = 0x07,          // where the particles are drawn (ParticlePlacement)
    PARTICLE_VU_FADE = 0x0B,
    PARTICLE_VU_TEXTURE_FRAMES = 0x0F,  // the texture frames' TEX0 writes
    PARTICLE_VU_GS_STATE = 0x30,        // the GS state packet; the colors end here
    PARTICLE_VU_PARTICLES = 0x34,       // the particles, in slots
};
// The quadwords of a GS state packet (BuildParticleStatePacket).
#define PARTICLE_STATE_PACKET_QWORDS 4
// The quadwords of a particle's slot from PARTICLE_VU_PARTICLES, which holds its velocity (stretched particles),
// look and position at these offsets, and of its sprite in the microprogram's output after the slots.
#define PARTICLE_SLOT_QWORDS 10
#define PARTICLE_SLOT_VELOCITY 1
#define PARTICLE_SLOT_LOOK 2
#define PARTICLE_SLOT_POSITION 3

// The GS state packets a particle packet starts with: ordinary and additive blending.
u8* g_blendedParticleStatePacket = NULL;
u8* g_additiveParticleStatePacket = NULL;

// Builds one of the two GS state packets the particle packets start with: an alpha test that
// keeps pixels of alpha 0x80 and up (the others still write the frame), a depth test, and the
// blend (source - subtracted) * source alpha + destination, subtracted the destination
// (GS_BLEND_DEST: ordinary blending) or zero (GS_BLEND_ZERO: additive). The packet ends with the GIF tag of
// the sprites, textured four-vertex strips, whose count the microprogram fills in.
void BuildParticleStatePacket(s32 subtracted, u8** outPacket)
{
    GifWriter writer;

    AllocatePermanentPacketBuffer(&writer, PARTICLE_STATE_PACKET_QWORDS);
    BeginGifTag(&writer, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&writer, GS_TEST_1, GS_TEST(1, GS_ATEST_GEQUAL, 0x80, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_GREATER));
    AddGifRegisterWrite(&writer, GS_ALPHA_1, GS_ALPHA(GS_BLEND_SOURCE, (u64)subtracted, GS_BLEND_SOURCE, GS_BLEND_DEST));
    ReserveGifPackedData(&writer, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_TEXTURED | GS_PRIM_BLEND, 0, 10,
                         GIF_REGS10(GIF_REG_AD, GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_ST, GIF_REG_XYZF2,
                                    GIF_REG_ST, GIF_REG_XYZF2, GIF_REG_ST, GIF_REG_XYZF2), NULL);
    CloseDmaTag(&writer);
    DetachPacketBuffer(&writer, NULL, outPacket);
}

// Startup entry: builds the two state packets.
void InitParticleStatePackets(void)
{
    BuildParticleStatePacket(GS_BLEND_DEST, &g_blendedParticleStatePacket);
    BuildParticleStatePacket(GS_BLEND_ZERO, &g_additiveParticleStatePacket);
}

// Takes a cleared particle chunk from the world's pool for the system (with cleared second ends when it is
// curved) and links it into the system's list; null when a pool is empty.
ParticleChunk* AcquireParticleChunk(ParticleSystem* self)
{
    ParticleChunk* chunk = (ParticleChunk*)PopFreeSlot(&self->world->particleChunkPool);
    if (!chunk) {
        return NULL;
    }
    FillMemory(chunk, 0, sizeof(ParticleChunk));
    if (self->motionMode == PARTICLE_MOTION_CURVED) {
        ParticleSecondEnd* secondEnds = (ParticleSecondEnd*)PopFreeSlot(&self->world->particleSecondEndPool);
        chunk->secondEnds = secondEnds;
        if (!secondEnds) {
            PushFreeSlot(&self->world->particleChunkPool, chunk);
            return NULL;
        }
        FillMemory(secondEnds, 0, PARTICLE_CHUNK_CAPACITY * sizeof(ParticleSecondEnd));
    }
    chunk->owner = self;
    AppendToList(&self->chunks, chunk);
    return chunk;
}

// Takes a chunk out of its system's chunk list and puts it on the deferred release list (back in
// the world's pool once the frame that drew it is done, RecycleFrameObjects).
void DetachParticleChunk(ParticleChunk* chunk)
{
    RemoveFromList(&chunk->owner->chunks, chunk);
    AppendToList(&g_detachedParticleChunks, chunk);
}

// Takes the world's first free particle system into use, empty, without a spawner and never faded, and adds
// it to its parent. Null when none is free.
ParticleSystem* AcquireParticleSystem(World* world)
{
    ParticleSystem* system = (ParticleSystem*)world->freeParticleSystems.head;
    if (system) {
        system->areaCullMode = PLACED_AREA_CULL_WHOLE;
        system->fadeCullMode = PLACED_FADE_CULL_WHOLE;
        system->spawner = NULL;
        system->outerFadeDistance = PARTICLE_FADE_DISTANCE_NONE;
        system->particleCount = 0;
        system->desc->addToParent(system);
    }
    return system;
}

// The particle system's init method: puts itself on the world's free list, sets up as a placed
// object, links its chunks through ParticleChunk::next, and is never faded nor its group put to sleep.
void InitParticleSystem(ParticleSystem* self)
{
    AppendToList(&self->world->freeParticleSystems, self);
    InitPlacedObject(self);
    SetListLinkOffset(&self->chunks, offsetof(ParticleChunk, next));
    u64 flags = self->flags;
    flags &= ~PLACED_FLAG_FADE_CULL_MODE_MASK;
    flags |= PLACED_FLAG_FADE_CULL_WHOLE;
    flags &= ~PLACED_FLAG_GROUP_MODE_MASK;
    self->outerFadeDistance = PARTICLE_FADE_DISTANCE_NONE;
    flags |= PLACED_FLAG_GROUP_FORCE_ON;
    self->flags = flags;
}

// The particle system's register method: moves itself from the world's free list to the
// list in use and registers the placed object.
void RegisterParticleSystem(ParticleSystem* self)
{
    RemoveFromList(&self->world->freeParticleSystems, self);
    AppendToList(&self->world->activeParticleSystems, self);
    RegisterPlacedObject(self);
}

// The particle system's unregister method: detaches every chunk, moves itself from the
// world's list in use to the deferred release list (back on the free list once the frame that drew
// it is done, RecycleFrameObjects) and unregisters it.
void UnregisterParticleSystem(ParticleSystem* self)
{
    ListWalk walk(&self->chunks);
    ParticleChunk* chunk;
    while ((chunk = (ParticleChunk*)walk.Next())) {
        DetachParticleChunk(chunk);
    }
    RemoveFromList(&self->world->activeParticleSystems, self);
    AppendToList(&g_releasedParticleSystems, self);
    UnregisterPlacedObject(self);
}

// Sets the material of the particles by its key (the first one when none has it). A system without colors takes
// the material's, halved, as its only one.
void SetParticleMaterial(ParticleSystem* self, s32 key)
{
    Material* material = FindMaterial(key);
    self->material = material;
    if (!material) {
        self->material = g_materials;
    }
    if (self->colorCount == 0) {
        self->colorCount = 1;
        for (s32 i = 0; i < 4; i++) {
            self->colors[0].channel[i] = (self->material->color[i] + 1) >> 1;
        }
    }
    BuildParticleTextureFrames(self);
}

// Makes a TEX0 write for each texture of the material, the frames of the particles' animation. The
// microprograms wrap a frame index by masking, so the count is a power of two (below
// PARTICLE_TEXTURE_FRAME_LIMIT): the first textures are written twice to fill it. Runs again when the camera's
// areas change, which moves the textures in GS memory.
void BuildParticleTextureFrames(ParticleSystem* self)
{
    TextureSet* table = self->material->textureSets;
    s32 count = 1;
    s32 duplicates = 0;
    for (s32 bits = table->imageCount >> 1; bits != 0; bits >>= 1) {
        count <<= 1;
    }
    if (count < table->imageCount) {
        count <<= 1;
    }
    while (count >= PARTICLE_TEXTURE_FRAME_LIMIT) {
        count >>= 1;
    }
    s32 imageCount = table->imageCount;
    if (imageCount < count) {
        duplicates = count - table->imageCount;
    }
    self->frameCount = count;
    // Bug: every image is written, even those past the count, so a material with more than
    // PARTICLE_TEXTURE_FRAME_LIMIT of them overruns the array.
    TextureRegWrite* write = self->frames;
    for (s32 i = 0; i < imageCount; i++) {
        write->value = GetTextureTex0(table, i, 0);
        write->reg = GS_TEX0_1;
        if (i < duplicates) {
            write[1] = *write;
            write++;
        }
        write++;
    }
}

// Takes how the particles look and move from a spawner's settings: sprite, colors (halved, last first),
// texture, the rate its frames run at and the curves, turned from the fraction of a particle's life to its
// age. Settings that neither accelerate, drag nor swirl give still particles.
void SetParticleSystemLook(ParticleSystem* self, SpawnSettings* settings)
{
    SpawnOutput* output = &settings->output;
    self->spriteKind = settings->output.particles.spriteKind;
    self->stretchScale = settings->output.particles.stretchScale;
    self->colorCount = settings->output.particles.colorCount;
    for (s32 i = 0; i < self->colorCount; i++) {
        s32 colorIndex = self->colorCount - i - 1;
        for (s32 j = 0; j < 4; j++) {
            self->colors[colorIndex].channel[j] = (settings->output.particles.colors[i].channel[j] + 1) >> 1;
        }
    }
    self->pairedColors = settings->output.particles.pairedColors;
    SetParticleMaterial(self, output->particles.materialKey);
    // With several texture frames: a rate to run through them all once in frameCycleTime, or once
    // over the life, or else the frame curve as it is.
    FillMemory(&self->frameCurve, 0, sizeof(self->frameCurve));
    s32 frameCount = self->frameCount;
    if (frameCount >= 2) {
        if (output->particles.frameCycleTime != 0.0f) {
            self->frameRate = (f32)frameCount / output->particles.frameCycleTime;
        } else if (output->particles.framesOverLife != 0) {
            self->frameRate = (f32)frameCount / settings->motion.life;
        } else {
            self->frameCurve = output->particles.frameCurve;
        }
    }
    RemapQuadraticParameter((Vec3*)&settings->motion.opacityCurve, 1.0f / settings->motion.life, 0.0f, &self->opacityCurve);
    RemapQuadraticParameter(&settings->output.particles.sizeCurve, 1.0f / settings->motion.life, 0.0f, &self->sizeCurve);
    RemapQuadraticParameter(&settings->output.particles.colorWeightCurve, 1.0f / settings->motion.life, 0.0f,
                            &self->colorWeightCurve);
    s32 motionMode = settings->output.particles.motionMode;
    self->motionMode = motionMode;
    s32 still = 0;
    if (motionMode == PARTICLE_MOTION_MOVING) {
        s32 unaccelerated = 0;
        if (fabsf(Vu0::ToFpuFloat(Vu0::Q(settings->motion.acceleration))) < 0.0001f
            && fabsf(Vu0::ToFloatY(Vu0::Q(settings->motion.acceleration))) < 0.0001f
            && fabsf(Vu0::ToFloatZ(Vu0::Q(settings->motion.acceleration))) < 0.0001f) {
            unaccelerated = 1;
        }
        if (unaccelerated && settings->motion.drag == 0.0f && settings->motion.swirlRate == 0.0f) {
            still = 1;
        }
    }
    if (still) {
        self->motionMode = PARTICLE_MOTION_STILL;
    }
    FillMemory(&self->velocityStep, 0, sizeof(self->velocityStep));
    if (self->motionMode == PARTICLE_MOTION_MOVING) {
        FillVelocityStep(&self->velocityStep, settings);
    }
}

// The particle system's update method: the system ends when its texture is not loaded in the camera's areas.
void UpdateParticleSystem(ParticleSystem* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    ResetRootRestFrames(self);
    if (!IsMaterialInAreas(self->material, g_camera->areaMask)) {
        self->desc->removeFromParent(self);
    }
}

// The particle system's add-listener method. An effect spawner that listens becomes the system's spawner,
// which gives it its fade distance; a shared one draws the particles at each of its instances
// (DrawParticleSystem), so they are not culled as a whole.
void AddParticleSystemListener(ParticleSystem* self, BaseObject* listener)
{
    AddObjectListener(self, listener);
    if (IsObjectOfKind(listener, CLASS_EFFECT_SPAWNER)) {
        EffectSpawner* spawner = (EffectSpawner*)listener;
        self->spawner = spawner;
        self->outerFadeDistance = spawner->outerFadeDistance;
        if (!IsListEmpty(&spawner->instances)) {
            self->areaCullMode = PLACED_AREA_CULL_NONE;
            self->fadeCullMode = PLACED_FADE_CULL_NONE;
        }
    }
}

// Moves count particles, packing the live ones to the front of the three arrays: the velocity is carried
// through the step matrix (BuildVelocityStepMatrix) and moves the position, and a spinning sprite turns. VU0
// moves one particle while the next is looked at (Vu0::ParticleStep), and grows the two bounds over the
// moved positions. Returns how many particles had ended.
s32 StepParticlesVu0(const Mat4A* stepMatrix, u128 dtBits, Vec4* pos, Vec4* vel, ParticleLook* looks, s32 count, s32 spriteKind,
                     void* lowBound, void* highBound)
{
    s32 last = -1;
    s32 dropped = 0;
    f32 now = g_gameTime;
    Vu0::ParticleStep::Start(Vu0::Q(stepMatrix->m[0]), Vu0::Q(stepMatrix->m[1]), Vu0::Q(stepMatrix->m[2]),
                               Vu0::Q(stepMatrix->m[3]), dtBits, *(u128*)lowBound, *(u128*)highBound, Vu0::Q(*vel), Vu0::Q(*pos));
    for (s32 i = 0; i < count; i++) {
        if (vel[i].w <= now) {
            dropped++;
            Vu0::ParticleStep::Wait();
        } else {
            last++;
            looks[last] = looks[i];
            if (spriteKind == PARTICLE_SPRITE_SPINNING) {
                looks[last].angle = WrapAngle(looks[i].angle + looks[i].turnRate * Vu0::ToFpuFloat(dtBits));
            }
            Vu0::ParticleStep::Wait();
            Vu0::ParticleStep::Results(Vu0::Q(vel[last]), Vu0::Q(pos[last]));
        }
        Vu0::ParticleStep::Next(Vu0::Q(vel[i + 1]), Vu0::Q(pos[i + 1]));
    }
    Vu0::ParticleStep::Bounds(*(u128*)lowBound, *(u128*)highBound);
    return dropped;
}

// Starts sending the first count particles of a bank to the scratchpad.
static inline void SendBankToScratchpad(ParticleBank* bank, s32 count)
{
    StartToSprChain(count * 16, bank->pos, count * 16, bank->vel, count * 16, bank->look, 0, 0);
}

// Ends a system with no particles left; otherwise puts it at the center of its particles' bounds, lo to hi, its
// radius reaching their corner.
static inline void FitParticleSystemToBounds(ParticleSystem* self, Quadratic16& lo, Quadratic16& hi, Vec4& center)
{
    if (self->particleCount <= 0) {
        self->desc->removeFromParent(self);
    } else {
        Vu0::Q(center) = Vu0::MulXSum(Vu0::Q(lo), Vu0::Scalar(0.5f), Vu0::Q(hi), Vu0::Scalar(0.5f));
        self->descriptor()->setPosition(self, &center);
        self->extentRadius = self->boundRadius = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Vec::Of(center), Vu0::Vec::Of(hi))));
    }
}

// Moves a moving system's particles in the scratchpad: each chunk's arrays are sent there while the chunk before
// is worked on, and the live particles come back into the chunk's other bank.
void StepMovingParticles(ParticleSystem* self, f32 dt)
{
    Quadratic16 lo = { F32_MAX, F32_MAX, F32_MAX, 0.0f };
    Quadratic16 hi = { -F32_MAX, -F32_MAX, -F32_MAX, 0.0f };
    Mat4A stepMatrix;
    ListWalk walk(&self->chunks);
    BuildVelocityStepMatrix(&self->velocityStep, dt, &stepMatrix);
    ParticleChunk* chunk = (ParticleChunk*)walk.Next();
    ParticleBank* bank = &chunk->banks[chunk->bank];
    SendBankToScratchpad(bank, chunk->count);
    while (chunk) {
        // Wait for this chunk's particles, and start sending the next one's into the other half.
        DmaChannel* channel = g_toSprChannel;
        WaitDmaChannel(channel, DMA_WAIT_BLOCK, 0);
        g_sprTransferIndex = 1 - g_sprTransferIndex;
        SprTransfer* transfer = &g_sprTransfers[g_sprTransferIndex];
        transfer->state = SPR_TRANSFER_WORKING;
        ParticleChunk* next = (ParticleChunk*)walk.Next();
        if (next) {
            bank = &next->banks[next->bank];
            SendBankToScratchpad(bank, next->count);
        }
        u128 dtBits = Vu0::ScalarInGpr(dt);
        s32 spriteKind = self->spriteKind;
        s32 dropped = StepParticlesVu0(&stepMatrix, dtBits, (Vec4*)CurrentSprTransferAddress(0),
                                       (Vec4*)CurrentSprTransferAddress(1),
                                       (ParticleLook*)CurrentSprTransferAddress(2), chunk->count, spriteKind, &lo, &hi);
        s32 otherBank = (chunk->bank + 1) & 1;
        bank = &chunk->banks[otherBank];
        StartFromSprChain(bank->pos, bank->vel, bank->look, 0);
        chunk->count -= dropped;
        self->particleCount -= dropped;
        if (chunk->count <= 0) {
            DetachParticleChunk(chunk);
        } else {
            chunk->bank = otherBank;
        }
        chunk = next;
    }
    Vec4 center;
    FitParticleSystemToBounds(self, lo, hi, center);
}

// The particle system's move method. The live particles of each chunk are moved into its other bank, closing
// the gaps of the ones that ended: a still system's by their own velocity, a curved one's along their Hermite
// segments. An emptied chunk is given back, and a system with no particle left ends.
void MoveParticleSystem(ParticleSystem* self, f32 dt)
{
    if (self->motionMode == PARTICLE_MOTION_MOVING) {
        StepMovingParticles(self, dt);
        return;
    }
    Quadratic16 lo = { F32_MAX, F32_MAX, F32_MAX, 0.0f };
    Quadratic16 hi = { -F32_MAX, -F32_MAX, -F32_MAX, 0.0f };
    ListWalk walk(&self->chunks);
    ParticleChunk* chunk = (ParticleChunk*)walk.Next();
    while (chunk) {
        ParticleBank* from = &chunk->banks[chunk->bank];
        s32 kept = 0;
        s32 dropped = 0;
        s32 otherBank = (chunk->bank + 1) & 1;
        ParticleBank* to = &chunk->banks[otherBank];
        for (s32 i = 0; i < chunk->count; i++) {
            Vec4* pos = &from->pos[i];
            Vec4* vel = &from->vel[i];
            Vec4* newPos = &to->pos[kept];
            Vec4* newVel = &to->vel[kept];
            f32 end = vel->w;
            if (end <= g_gameClock.time) {
                dropped++;
                continue;
            }
            switch (self->motionMode) {
            case PARTICLE_MOTION_STILL: {
                Vu0::Vec velocity = Vu0::Vec::Of(*vel);
                Vu0::V(*newVel) = velocity;
                Vu0::V(*newPos) = Vu0::MulAddX(Vu0::Vec::Of(*pos), velocity, Vu0::Vec::Scalar(dt));
                break;
            }
            case PARTICLE_MOTION_CURVED: {
                end -= g_gameClock.time;
                EvaluateHermiteVectorSegment(end, MinF(end, dt), 1.0f, pos, vel, &chunk->secondEnds[i].pos,
                                             &chunk->secondEnds[i].vel, newPos, newVel, NULL);
                if (kept != i) {
                    chunk->secondEnds[kept] = chunk->secondEnds[i];
                }
                break;
            }
            }
            newPos->w = pos->w;
            newVel->w = vel->w;
            ParticleLook* look = &from->look[i];
            ParticleLook* newLook = &to->look[kept];
            *newLook = *look;
            if (self->spriteKind == PARTICLE_SPRITE_SPINNING) {
                newLook->angle = WrapAngle(look->angle + look->turnRate * dt);
            }
            Vu0::Q(lo) = Vu0::Min(Vu0::Q(lo), Vu0::Q(*newPos));
            Vu0::Q(hi) = Vu0::Max(Vu0::Q(hi), Vu0::Q(*newPos));
            kept++;
        }
        chunk->count -= dropped;
        self->particleCount -= dropped;
        if (chunk->count <= 0) {
            DetachParticleChunk(chunk);
        } else {
            chunk->bank = otherBank;
        }
        chunk = (ParticleChunk*)walk.Next();
    }
    Vec4 center;
    FitParticleSystemToBounds(self, lo, hi, center);
}

// The particle system's draw method: queues the deferred request that draws its particles, with the
// transform's fade.
void QueueParticleSystemDraw(ParticleSystem* self, Camera* camera, FadedTransform* transform)
{
    DeferredRequest request;
    FillMemory(&request, 0, sizeof(request));
    request.group = DRAW_GROUP_PARTICLES;
    request.callback = DrawParticleSystem;
    request.depth = 0.0f;
    if (transform) {
        request.transform.outerFade = transform->outerFade;
    } else {
        request.transform.outerFade = 1.0f;
    }
    request.particles = self;
    QueueDeferredRequest(&request);
}

// Where a system's particles are drawn, and how faded.
struct ParticlePlacement {
    Mat4A matrix;
    f32 fade;
};

// The deferred draw of a particle system: one packet a chunk, drawn once at each placement. A particle's sprite
// is made from its slot by its sprite kind's microprogram (src/vu/particle_outline.vsm).
void DrawParticleSystem(DeferredRequest* request)
{
    ParticlePlacement inWorld;
    ParticlePlacement* placements;
    s32 placementCount;
    PushBackMemoryMark();
    ParticleSystem* self = request->particles;
    if (self->spawner && !IsListEmpty(&self->spawner->instances)) {
        // A shared spawner's particles are drawn at each of its instances the camera sees.
        placementCount = 0;
        ListWalk walk(&self->spawner->instances);
        placements =
            (ParticlePlacement*)AllocateBackMemory(CountListItems(&self->spawner->instances) * sizeof(ParticlePlacement));
        ParticlePlacement* placement = placements;
        EffectSpawner* instance;
        while ((instance = (EffectSpawner*)walk.Next())) {
            if ((instance->visibilityMask & g_camera->areaMask) == g_camera->areaMask && IsObjectAttached(instance)) {
                Vec4 pos;
                Mat3 rot;
                if (instance->settings->shape.target) {
                    pos = instance->settings->shape.target->worldPos;
                    rot = instance->settings->shape.target->worldRot;
                } else {
                    pos = instance->worldPos;
                    if (instance->parent) {
                        rot = instance->parent->worldRot;
                    } else {
                        rot = g_identityMatrix;
                    }
                }
                f32 radius = self->boundRadius;
                Camera* camera = g_camera;
                u128 toCenter = Vu0::Sub(Vu0::Add(Vu0::Rotate(rot, Vu0::Vec::Of(self->pos)), Vu0::Vec::Of(pos)),
                                         Vu0::Vec::Of(camera->position)).q;
                u128 ones = Vu0::Ones();
                if ((Vu0::PlaneSigns(Vu0::Q(camera->planes[0]), Vu0::Q(camera->planes[1]), Vu0::Q(camera->planes[2]),
                                     toCenter, ones, Vu0::Scalar(radius)) ^ CAMERA_ALL_PLANES_INSIDE) == 0) {
                    if (ComputeCameraDistanceFade(camera, toCenter, &placement->fade, radius, instance->outerFadeDistance) != 0) {
                        BuildMatrixFromRotationAndTranslation(&pos, &rot, &placement->matrix);
                        placement++;
                        placementCount++;
                    }
                }
            }
        }
        if (placementCount == 0) {
            PopBackMemoryMark();
            return;
        }
    } else {
        placements = &inWorld;
        placementCount = 1;
        inWorld.matrix = g_identityMatrix4.m;
        inWorld.fade = request->transform.outerFade;
    }
    s32 sentChunks = 0;
    BeginDmaTag(&g_vifPacketWriter);
    ListWalk walk(&self->chunks);
    ParticleChunk* chunk;
    while ((chunk = (ParticleChunk*)walk.Next())) {
        SwitchVu1Buffer();
        // The first chunk in each of VU1's two buffers also brings what all chunks share.
        if (sentChunks++ < 2) {
            ParticleViewParams* view;
            ParticleDrawParams* draw;
            ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, 1, PARTICLE_VU_VIEW, NULL, &view);
            Camera* camera = g_camera;
            view->scaleX = camera->projection.m[0][0];
            view->scaleY = camera->projection.m[1][1];
            view->stretchScale = self->stretchScale;
            view->time = g_gameClock.time;
            ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, 1, PARTICLE_VU_DRAW, NULL, &draw);
            draw->flags = 0;
            if (self->pairedColors != 0) {
                draw->flags |= PARTICLE_DRAW_PAIRED_COLORS;
            }
            draw->colorCount = self->colorCount;
            draw->frameCount = self->frameCount;
            draw->timeStep = g_gameClock.step;
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_8, self->colorCount, self->colors,
                           PARTICLE_VU_GS_STATE - self->colorCount);
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V3_32, 1, &self->opacityCurve, PARTICLE_VU_OPACITY_CURVE);
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V3_32, 1, &self->sizeCurve, PARTICLE_VU_SIZE_CURVE);
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V3_32, 1, &self->frameCurve, PARTICLE_VU_FRAME_CURVE);
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V3_32, 1, &self->colorWeightCurve, PARTICLE_VU_COLOR_WEIGHT_CURVE);
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, PARTICLE_STATE_PACKET_QWORDS,
                           (self->material->flags & MATERIAL_FLAG_ADDITIVE) != 0 ? g_additiveParticleStatePacket
                                                                                 : g_blendedParticleStatePacket,
                           PARTICLE_VU_GS_STATE);
            WriteVifUnpackRef(&g_vifPacketWriter, VIF_UNPACK_V4_32, self->frameCount, self->frames,
                              PARTICLE_VU_TEXTURE_FRAMES, NULL);
        }
        ParticleBank* bank = &chunk->banks[chunk->bank];
        u16 layout[3];
        layout[0] = PARTICLE_VU_PARTICLES;
        layout[1] = chunk->count * PARTICLE_SLOT_QWORDS + PARTICLE_VU_PARTICLES;
        layout[2] = chunk->count;
        WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V3_16, 1, layout, PARTICLE_VU_LAYOUT);
        for (s32 i = 0; i < placementCount; i++) {
            ParticlePlacement* placement = &placements[i];
            Vec4 fade;
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, 4, &placement->matrix, PARTICLE_VU_MATRIX);
            fade.x = placement->fade;
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, 1, &fade, PARTICLE_VU_FADE);
            // Each array fills one quadword of every slot.
            WriteVifStcycl(&g_vifPacketWriter, 1, PARTICLE_SLOT_QWORDS);
            if (self->spriteKind == PARTICLE_SPRITE_STRETCHED) {
                WriteVifUnpackRef(&g_vifPacketWriter, VIF_UNPACK_V4_32, chunk->count, bank->vel,
                                  layout[0] + PARTICLE_SLOT_VELOCITY, NULL);
            }
            WriteVifUnpackRef(&g_vifPacketWriter, VIF_UNPACK_V4_32, chunk->count, bank->look,
                              layout[0] + PARTICLE_SLOT_LOOK, NULL);
            WriteVifUnpackRef(&g_vifPacketWriter, VIF_UNPACK_V4_32, chunk->count, bank->pos,
                              layout[0] + PARTICLE_SLOT_POSITION, NULL);
            WriteVifStcycl(&g_vifPacketWriter, 1, 1);
            switch (self->spriteKind) {
            case PARTICLE_SPRITE_PLAIN:
                WriteVifMscal(&g_vifPacketWriter, g_plainParticleProgram);
                break;
            case PARTICLE_SPRITE_STRETCHED:
                WriteVifMscal(&g_vifPacketWriter, g_stretchedParticleProgram);
                break;
            case PARTICLE_SPRITE_SPINNING:
                WriteVifMscal(&g_vifPacketWriter, g_spinningParticleProgram);
                break;
            }
            WriteVifFlush(&g_vifPacketWriter);
        }
    }
    CloseDmaTag(&g_vifPacketWriter);
    PopBackMemoryMark();
}

// When the camera's areas change: makes the texture frames again of every system in use whose texture is
// loaded in the new ones.
void RebuildParticleTexturesInAreas(s32 areaMask)
{
    if (areaMask != 0) {
        ListFrame frame;
        ParticleSystem* system = (ParticleSystem*)g_currentWorld->activeParticleSystems.head;
        while (system) {
            if (IsMaterialInAreas(system->material, areaMask)) {
                BuildParticleTextureFrames(system);
            }
            system = system->next;
        }
    }
}
