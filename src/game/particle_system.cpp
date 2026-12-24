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
#include "functions/spr_transfer.h"
#include "functions/placed_object.h"
#include "functions/object_class.h"
#include "functions/gif_writer.h"
#include "functions/placed_object_model.h"
#include "functions/slot_pool.h"
#include "functions/math_helpers.h"
#include "functions/vif_writer.h"
#include "vif_unpack.h"
#include "functions/particle_system.h"
#include "functions/heap.h"
#include "functions/object_list.h"
#include "functions/packet_writer.h"
#include "spr_block.h"
#include "dma_channel.h"
#include "gs_registers.h"
#include "class_id.h"
#include "gs_color.h"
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
#include "vector_tests.h"

// Where a chunk's particles are, at PARTICLE_VU_LAYOUT.
struct ParticleLayout {
    u16 start;              // the quadword addresses of the first slot and of the end of the last
    u16 end;
    u16 count;
};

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

// Where a system's particles are drawn, and how faded.
struct ParticlePlacement {
    Mat4A matrix;
    f32 fade;
};

// The particle microprograms' VU memory (quadword addresses, src/vu/particle_outline.vsm).
enum ParticleVuAddress {
    PARTICLE_VU_LAYOUT = 0x00,          // ParticleLayout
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
// look and position at these offsets. The microprogram writes the particle's sprite over them.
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
        chunk->secondEnds = (ParticleSecondEnd*)PopFreeSlot(&self->world->particleSecondEndPool);
        if (!chunk->secondEnds) {
            PushFreeSlot(&self->world->particleChunkPool, chunk);
            return NULL;
        }
        FillMemory(chunk->secondEnds, 0, PARTICLE_CHUNK_CAPACITY * sizeof(ParticleSecondEnd));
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
        system->outerFadeDistance = DEFAULT_OUTER_FADE_DISTANCE;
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
    self->fadeCullMode = PLACED_FADE_CULL_WHOLE;
    self->outerFadeDistance = DEFAULT_OUTER_FADE_DISTANCE;
    ForceGroupOn(self);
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
    while ((chunk = NextInList<ParticleChunk>(&walk))) {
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
    self->material = FindMaterial(key);
    if (!self->material) {
        self->material = g_materials;
    }
    if (self->colorCount == 0) {
        self->colorCount = 1;
        for (s32 i = 0; i < 4; i++) {
            self->colors[0].channel[i] = HalveColorLevel(self->material->color[i]);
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
    if (table->imageCount < count) {
        duplicates = count - table->imageCount;
    }
    s32 imageCount = table->imageCount;
    self->frameCount = count;
    // Bug: every image is written, even those past the count, so a material with more than
    // PARTICLE_TEXTURE_FRAME_LIMIT of them overruns the array.
    TextureRegWrite* write = self->frames;
    for (s32 i = 0; i < imageCount; i++) {
        write->value = GetTextureTex0(table, i, 0);
        write->reg = GS_TEX0_1;
        if (i < duplicates) {
            write[1] = write[0];
            write++;
        }
        write++;
    }
}

// Takes how the particles look and move from a spawner's settings: sprite, colors (halved, last first),
// texture, the rate its frames run at and the curves, turned from the fraction of a particle's life to its
// age. Settings that neither accelerate, drag nor swirl give particles that keep their velocity.
void SetParticleSystemLook(ParticleSystem* self, SpawnSettings* settings)
{
    SpawnOutput* output = &settings->output;
    self->spriteKind = settings->output.particles.spriteKind;
    self->stretchScale = settings->output.particles.stretchScale;
    self->colorCount = settings->output.particles.colorCount;
    for (s32 i = 0; i < self->colorCount; i++) {
        s32 colorIndex = self->colorCount - i - 1;
        for (s32 j = 0; j < 4; j++) {
            self->colors[colorIndex].channel[j] = HalveColorLevel(settings->output.particles.colors[i].channel[j]);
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
    RemapQuadraticParameter((QuadraticCurve*)&settings->motion.opacityCurve, 1.0f / settings->motion.life, 0.0f,
                            &self->opacityCurve);
    RemapQuadraticParameter(&settings->output.particles.sizeCurve, 1.0f / settings->motion.life, 0.0f, &self->sizeCurve);
    RemapQuadraticParameter(&settings->output.particles.colorWeightCurve, 1.0f / settings->motion.life, 0.0f,
                            &self->colorWeightCurve);
    self->motionMode = settings->output.particles.motionMode;
    s32 steady = self->motionMode == PARTICLE_MOTION_MOVING
        && IsVectorNegligible(Vu0::Q(settings->motion.acceleration), 0.0001f) && settings->motion.drag == 0.0f
        && settings->motion.swirlRate == 0.0f;
    if (steady) {
        self->motionMode = PARTICLE_MOTION_STEADY;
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
// moves one particle while the next is looked at (Vu0::ParticleStep), and grows the bounds, lo to hi, over the
// moved positions. timeStep is in seconds, as a VU0 scalar. Returns how many particles had ended.
s32 StepParticlesVu0(const Mat4A* stepMatrix, u128 timeStep, Vec4* pos, Vec4* vel, ParticleLook* looks, s32 count, s32 spriteKind,
                     Quadratic16& lo, Quadratic16& hi)
{
    s32 last = -1;
    s32 dropped = 0;
    f32 now = g_gameClock.time;
    Vu0::ParticleStep::Start(Vu0::Q(stepMatrix->m[0]), Vu0::Q(stepMatrix->m[1]), Vu0::Q(stepMatrix->m[2]),
                               Vu0::Q(stepMatrix->m[3]), timeStep, Vu0::Q(lo), Vu0::Q(hi), Vu0::Q(*vel), Vu0::Q(*pos));
    for (s32 i = 0; i < count; i++) {
        if (vel[i].w <= now) {
            dropped++;
            Vu0::ParticleStep::Wait();
        } else {
            last++;
            looks[last] = looks[i];
            if (spriteKind == PARTICLE_SPRITE_SPINNING) {
                looks[last].angle = WrapAngle(looks[i].angle + looks[i].turnRate * Vu0::ToFpuFloat(timeStep));
            }
            Vu0::ParticleStep::Wait();
            Vu0::ParticleStep::Results(Vu0::Q(vel[last]), Vu0::Q(pos[last]));
        }
        Vu0::ParticleStep::Next(Vu0::Q(vel[i + 1]), Vu0::Q(pos[i + 1]));
    }
    Vu0::ParticleStep::Bounds(Vu0::Q(lo), Vu0::Q(hi));
    return dropped;
}

// The blocks of a bank's arrays in the scratchpad.
enum ParticleBankBlock {
    PARTICLE_BLOCK_POSITION = 0,
    PARTICLE_BLOCK_VELOCITY = 1,
    PARTICLE_BLOCK_LOOK = 2,
};

// The bank a chunk's particles are moved into.
static inline s32 OtherParticleBank(const ParticleChunk* chunk)
{
    return (chunk->bank + 1) & 1;
}

// Ends a chunk's move: its live particles are in the given bank now, less the dropped ones, which have ended. A chunk
// with none left is detached.
static inline void SwitchParticleBank(ParticleSystem* self, ParticleChunk* chunk, s32 bank, s32 dropped)
{
    chunk->count -= dropped;
    self->particleCount -= dropped;
    if (chunk->count <= 0) {
        DetachParticleChunk(chunk);
    } else {
        chunk->bank = bank;
    }
}

// Starts sending the first count particles of a bank to the scratchpad, one block for each array (ParticleBankBlock).
static inline void SendBankToScratchpad(ParticleBank* bank, s32 count)
{
    StartToSprChain(count * sizeof(Vec4), bank->pos, count * sizeof(Vec4), bank->vel,
                    count * sizeof(ParticleLook), bank->look, 0, 0);
}

// Ends a system with no particles left; otherwise puts it at the center of its particles' bounds, lo to hi, its
// radius reaching their corner.
static inline void FitParticleSystemToBounds(ParticleSystem* self, Quadratic16& lo, Quadratic16& hi, Vec4& center)
{
    if (self->particleCount <= 0) {
        self->desc->removeFromParent(self);
    } else {
        Vu0::Q(center) = Vu0::PointBetween(lo, hi, 0.5f);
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
    ParticleChunk* chunk = NextInList<ParticleChunk>(&walk);
    ParticleBank* bank = &chunk->banks[chunk->bank];
    SendBankToScratchpad(bank, chunk->count);
    while (chunk) {
        // Wait for this chunk's particles, and start sending the next one's into the other half.
        TakeSentSprTransfer();
        ParticleChunk* next = NextInList<ParticleChunk>(&walk);
        if (next) {
            bank = &next->banks[next->bank];
            SendBankToScratchpad(bank, next->count);
        }
        s32 spriteKind = self->spriteKind;
        Vec4* pos = (Vec4*)CurrentSprTransferAddress(PARTICLE_BLOCK_POSITION);
        Vec4* vel = (Vec4*)CurrentSprTransferAddress(PARTICLE_BLOCK_VELOCITY);
        ParticleLook* looks = (ParticleLook*)CurrentSprTransferAddress(PARTICLE_BLOCK_LOOK);
        s32 dropped = StepParticlesVu0(&stepMatrix, Vu0::ScalarInGpr(dt), pos, vel, looks, chunk->count, spriteKind, lo, hi);
        s32 otherBank = OtherParticleBank(chunk);
        bank = &chunk->banks[otherBank];
        StartFromSprChain(bank->pos, bank->vel, bank->look, 0);
        SwitchParticleBank(self, chunk, otherBank, dropped);
        chunk = next;
    }
    Vec4 center;
    FitParticleSystemToBounds(self, lo, hi, center);
}

// The particle system's move method. The live particles of each chunk are moved into its other bank, closing
// the gaps of the ones that ended: a steady system's by their own velocity, a curved one's along their Hermite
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
    ParticleChunk* chunk = NextInList<ParticleChunk>(&walk);
    while (chunk) {
        ParticleBank* from = &chunk->banks[chunk->bank];
        s32 kept = 0;
        s32 dropped = 0;
        s32 otherBank = OtherParticleBank(chunk);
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
            case PARTICLE_MOTION_STEADY: {
                Vu0::Vec velocity = Vu0::Vec::Of(*vel);
                Vu0::V(*newVel) = velocity;
                Vu0::V(*newPos) = Vu0::MulAddX(Vu0::Vec::Of(*pos), velocity, Vu0::Vec::Scalar(dt));
                break;
            }
            case PARTICLE_MOTION_CURVED: {
                end -= g_gameClock.time; // the time left
                ParticleSecondEnd* secondEnd = &chunk->secondEnds[i];
                EvaluateHermiteVectorSegment(end, MinF(end, dt), 1.0f, pos, vel, &secondEnd->pos, &secondEnd->vel,
                                             newPos, newVel, NULL);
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
        SwitchParticleBank(self, chunk, otherBank, dropped);
        chunk = NextInList<ParticleChunk>(&walk);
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
    request.transform.outerFade = transform ? transform->outerFade : 1.0f;
    request.particles = self;
    QueueDeferredRequest(&request);
}

// The frame a shared spawner's instance draws the particles in: its target's, or its own place turned as its parent.
static inline void GetSpawnerFrame(EffectSpawner* instance, Vec4& pos, Mat3& rot)
{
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
}

// Writes what all of a system's chunks share.
static inline void WriteParticleSystemState(ParticleSystem* self)
{
    ParticleViewParams* view;
    ParticleDrawParams* draw;
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, 1, PARTICLE_VU_VIEW, NULL, &view);
    view->scaleX = g_camera->projection.m[0][0];
    view->scaleY = g_camera->projection.m[1][1];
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

// Starts the microprogram that draws a sprite kind on the particles unpacked last.
static inline void StartParticleProgram(s32 spriteKind)
{
    switch (spriteKind) {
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
}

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
        while ((instance = NextInList<EffectSpawner>(&walk))) {
            if ((instance->visibilityMask & g_camera->areaMask) == g_camera->areaMask && IsObjectAttached(instance)) {
                Vec4 pos;
                Mat3 rot;
                GetSpawnerFrame(instance, pos, rot);
                f32 radius = self->boundRadius;
                u128 toCenter = Vu0::Sub(Vu0::Add(Vu0::Rotate(rot, Vu0::Vec::Of(self->pos)), Vu0::Vec::Of(pos)),
                                         Vu0::Vec::Of(g_camera->position)).q;
                if (IsSphereInFrustum(g_camera, toCenter, radius)
                    && ComputeCameraDistanceFade(g_camera, toCenter, &placement->fade, radius,
                                                 instance->outerFadeDistance) != 0) {
                    BuildMatrixFromRotationAndTranslation(&pos, &rot, &placement->matrix);
                    placement++;
                    placementCount++;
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
    while ((chunk = NextInList<ParticleChunk>(&walk))) {
        SwitchVu1Buffer();
        // The first chunk in each of VU1's buffers also brings what all chunks share.
        if (sentChunks++ < VU1_BUFFER_COUNT) {
            WriteParticleSystemState(self);
        }
        ParticleBank* bank = &chunk->banks[chunk->bank];
        ParticleLayout layout;
        layout.start = PARTICLE_VU_PARTICLES;
        layout.end = chunk->count * PARTICLE_SLOT_QWORDS + PARTICLE_VU_PARTICLES;
        layout.count = chunk->count;
        WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V3_16, 1, &layout, PARTICLE_VU_LAYOUT);
        for (s32 i = 0; i < placementCount; i++) {
            ParticlePlacement* placement = &placements[i];
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, 4, &placement->matrix, PARTICLE_VU_MATRIX);
            Vec4 fade;
            fade.x = placement->fade;
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, 1, &fade, PARTICLE_VU_FADE);
            // Each array fills one quadword of every slot.
            WriteVifStcycl(&g_vifPacketWriter, 1, PARTICLE_SLOT_QWORDS);
            if (self->spriteKind == PARTICLE_SPRITE_STRETCHED) {
                WriteVifUnpackRef(&g_vifPacketWriter, VIF_UNPACK_V4_32, chunk->count, bank->vel,
                                  layout.start + PARTICLE_SLOT_VELOCITY, NULL);
            }
            WriteVifUnpackRef(&g_vifPacketWriter, VIF_UNPACK_V4_32, chunk->count, bank->look,
                              layout.start + PARTICLE_SLOT_LOOK, NULL);
            WriteVifUnpackRef(&g_vifPacketWriter, VIF_UNPACK_V4_32, chunk->count, bank->pos,
                              layout.start + PARTICLE_SLOT_POSITION, NULL);
            WriteVifStcycl(&g_vifPacketWriter, 1, 1);
            StartParticleProgram(self->spriteKind);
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
        for (ParticleSystem* system = (ParticleSystem*)g_currentWorld->activeParticleSystems.head; system;
             system = system->next) {
            if (IsMaterialInAreas(system->material, areaMask)) {
                BuildParticleTextureFrames(system);
            }
        }
    }
}
