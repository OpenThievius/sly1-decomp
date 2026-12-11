// SPDX-License-Identifier: CC0-1.0
// The particle systems, 0x139B70 to 0x13B4C0 (its .rodata from 0x249D64, its .data from
// 0x261314): the two alpha state packets the particle packets start with (BuildAlphaStatePacket,
// InitAlphaStatePackets), the particle chunks and the particle systems (class 0x4D): their look,
// their particles' motion and their draw packets. Its end is child_group_object.cpp's proved start; its start is not proved by
// retail, only by the change of role from the blend animations (blend_animation.cpp): no
// function before 0x139C38 reads .rodata or .data, so the cut could lie from 0x139B38 to
// 0x139C38. The alpha state packets belong here: their two words are this file's .data, which
// WriteListedObjectParticlePacket reads. The name is ours, after its role.
#include "common.h"
#include "game_clock.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "list_iter.h"
#include "buffered_stream.h"
#include "key_id.h"
#include "world_listed_object.h"
#include "effect_spawner.h"
#include "world.h"
#include "child_group_object.h"
#include "aim_blend_grid.h"
#include "packet_writer.h"
#include "owned_record.h"
#include "object_message.h"
#include "globals.h"
#include "anim_curve.h"
#include "attachment.h"
#include "cursor_animator.h"
#include "texture_table.h"
#include "vu0.h"
#include "placed_object.h"
#include "collider.h"
#include "spr_transfer.h"
#include "functions/anim_record.h"
#include "functions/base_object.h"
#include "functions/child_group_object.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/curve_segment.h"
#include "functions/effect_spawner.h"
#include "functions/group_marker.h"
#include "functions/matrix.h"
#include "functions/object_properties.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/state_walker.h"
#include "functions/math_helpers.h"
#include "functions/vif_writer.h"
#include "functions/world_contacts.h"
#include "functions/world_listed_object.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/object_list.h"
#include "functions/packet_writer.h"
#include "contact_parts.h"
#include "spr_block.h"
#include "dma_channel.h"
#include "gs_registers.h"
#include "class_id.h"
#include "math_constants.h"
#include "look_source.h"

// How a particle system's particles move each frame (WorldListedObject::motionMode).
enum ParticleMotionMode {
    PARTICLE_MOTION_MOVING = 0,     // their velocities turned, dragged and accelerated by the system's
                                    // velocity step, then the positions moved (StepListedObjectParticles)
    PARTICLE_MOTION_STILL = 1,      // each moves by its own velocity, which never changes
    PARTICLE_MOTION_CURVED = 2,     // each follows a Hermite segment to the second end its chunk's extra
                                    // record keeps (GenerateSpawnSetupPair), reached at its end time
};

// A bank of a particle chunk (OwnedRecord::points) holds three arrays of PARTICLE_CHUNK_CAPACITY
// vectors: the positions (w: the time the particle was born), the velocities (w: the time it ends)
// and the looks (x: its color index, y: its first texture frame, z: its turn rate, w: its angle).
#define PARTICLE_CHUNK_CAPACITY 0x2C
#define PARTICLE_CHUNK_VELOCITIES PARTICLE_CHUNK_CAPACITY
#define PARTICLE_CHUNK_LOOKS (2 * PARTICLE_CHUNK_CAPACITY)

// How a particle system's particles are drawn (WorldListedObject::spriteKind, from the spawn
// record): which of the three microprograms (src/vu/alternate.vsm) turns each into a sprite.
enum ParticleSpriteKind {
    PARTICLE_SPRITE_PLAIN = 0,      // a square facing the screen (g_listedParticleProgram0)
    PARTICLE_SPRITE_STRETCHED = 1,  // drawn along its velocity, stretchScale times a frame's travel long
                                    // (the velocities are sent too; g_listedParticleProgram1)
    PARTICLE_SPRITE_SPINNING = 2,   // a square turned by its angle, which turns by its rate every step
                                    // (g_listedParticleProgram2)
};

// The size of the extra record a curved system's chunk carries (World::renderSlotPool): the two
// vectors of each particle's second end.
#define PARTICLE_CHUNK_EXTRA_SIZE 0x580
// The far fade distance a particle system starts with: never faded.
#define PARTICLE_FADE_DISTANCE_NONE 1e10f
// The texture frames a particle system keeps at most (WorldListedObject::frames).
#define PARTICLE_TEXTURE_FRAME_LIMIT 0x20

// The particle microprograms' VU memory (quadword addresses), as WriteListedObjectParticlePacket fills it.
enum ParticleVuAddress {
    PARTICLE_VU_LAYOUT = 0x00,            // the points' start, the output's start, the count
    PARTICLE_VU_CURVES = 0x01,            // the four quadratic curves of a particle's age (opacityCurve, sizeCurve,
                                          // frameCurve, colorWeightCurve)
    PARTICLE_VU_VIEW = 0x05,              // the projection's x and y scales, stretchScale, the time
    PARTICLE_VU_DRAW = 0x06,              // paired colors, color count, texture frame count, the frame step
    PARTICLE_VU_FRAME = 0x07,             // the matrix of the frame drawn at
    PARTICLE_VU_FADE = 0x0B,              // its fade
    PARTICLE_VU_TEXTURE_FRAMES = 0x0F,    // the texture frames' TEX0 writes
    PARTICLE_VU_GS_STATE = 0x30,          // the GS state packet (the colors end here)
    PARTICLE_VU_POINTS = 0x34,            // the points
};

// AnimRecord::flags bit: its particles are drawn additively (g_alphaStatePacket2).
#define ANIM_RECORD_FLAG_ADDITIVE 0x1

// The deferred draw request SubmitWorldListedObjectBlock queues for WriteListedObjectParticlePacket
// (an entry of g_deferredRequests).
struct ParticleDrawRequest {
    void (*fn)(void* self);     // 0x00: the draw function
    s32 zero;                   // 0x04
    s32 group;                  // 0x08: the group the request is drawn in (a row of g_groupMarkers)
    u8 pad0[0x50 - 0x0C];
    f32 fade;                   // 0x50: the fade the single identity frame is drawn with
    u8 pad1[0x60 - 0x54];
    void* owner;                // 0x60: the particle system
    u8 pad2[0x80 - 0x64];
};
typedef char check_ParticleDrawRequest[sizeof(ParticleDrawRequest) == 0x80 ? 1 : -1];

// The draw group of the particle packets: marker row 15, one of the rows drawn with the alternate
// microprogram image loaded (docs/VU_MICROCODE.md, "The alternate program").
#define PARTICLE_DRAW_GROUP 0xF

// A walk of a list on g_activeListFrames (the frame a removal during the walk fixes up), popped
// when it ends.
struct ViewListWalk {
    void* list;
    u8* link;
    s32 offset;
    ViewListWalk* prev;
    ViewListWalk(void* l)
    {
        list = l;
        link = (u8*)l;
        offset = ((ObjectList*)l)->offset;
        prev = (ViewListWalk*)g_activeListFrames;
        g_activeListFrames = (ListFrame*)this;
    }
    ~ViewListWalk() { g_activeListFrames = (ListFrame*)prev; }
    void* Next()
    {
        void* n = *(void**)link;
        link = (u8*)n + offset;
        return n;
    }
};

extern u8 g_listedParticleProgram0[];
extern u8 g_listedParticleProgram1[];
extern u8 g_listedParticleProgram2[];

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" s32 WaitDmaChannel(DmaChannel* ch, s32 mode, s32 timeout);
s32 ComputeCameraDistanceFade(Camera* self, u128 d, f32* fade, f32 radius, f32 distance);

// The file's .data: the two words InitAlphaStatePackets registers with BuildAlphaStatePacket (4-aligned, so
// the .data starts right after binocucom.cpp's; 0x26131C is padding before class 0x3B's).
s32 g_alphaStatePacket1 = 0;
s32 g_alphaStatePacket2 = 0;

// Builds one of the two GS state packets the particle packets start with: an alpha test that
// keeps pixels of alpha 0x80 and up (the others still write the frame), a depth test, and the
// blend (source - B) * source alpha + destination, B the destination for index 1 (ordinary
// blending) or zero for index 2 (additive). It reserves a textured four-vertex strip after them
// and hands the buffer over through outPacket.
void BuildAlphaStatePacket(s32 index, void* outPacket)
{
    PacketWriter writer;

    InitGifPacket(&writer);
    AllocatePacketBuffer(&writer, 4);
    BeginGifTag(&writer, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&writer, GS_TEST_1, GS_TEST(1, GS_ATEST_GEQUAL, 0x80, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_GREATER));
    AddGifRegisterWrite(&writer, GS_ALPHA_1, GS_ALPHA(GS_BLEND_SOURCE, (u64)index, GS_BLEND_SOURCE, GS_BLEND_DEST));
    ReserveGifPackedData(&writer, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_TEXTURED | GS_PRIM_BLEND, 0, 10,
                         GIF_REGS10(GIF_REG_AD, GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_ST, GIF_REG_XYZF2,
                                    GIF_REG_ST, GIF_REG_XYZF2, GIF_REG_ST, GIF_REG_XYZF2), 0);
    CloseDmaTag(&writer);
    DetachPacketBuffer(&writer, 0, (u8**)outPacket);
}

// Startup entry: builds the two alpha state packets (indices 1 and 2).
void InitAlphaStatePackets(void)
{
    BuildAlphaStatePacket(1, &g_alphaStatePacket1);
    BuildAlphaStatePacket(2, &g_alphaStatePacket2);
}

// Takes a cleared particle chunk from the world's pool for the system (plus a cleared extra record
// when it is curved) and links it into the system's chunk list; 0 when a pool is empty.
OwnedRecord* AcquireOwnedRecord(WorldListedObject* owner)
{
    OwnedRecord* record = (OwnedRecord*)PopFreeSlot(&owner->world->listedRecordPool);
    if (!record) {
        return 0;
    }
    FillMemory(record, 0, sizeof(OwnedRecord));
    if (owner->motionMode != PARTICLE_MOTION_CURVED) {
        record->owner = owner;
    } else {
        void* extra = PopFreeSlot(&owner->world->renderSlotPool);
        record->secondEnds = (VecPair*)extra;
        if (extra) {
            FillMemory(extra, 0, PARTICLE_CHUNK_EXTRA_SIZE);
            record->owner = owner;
        } else {
            // No extra record left: the main one goes back too.
            PushFreeSlot(&owner->world->listedRecordPool, record);
            return 0;
        }
    }
    AppendToList((ObjectList*)&owner->chunks, record);
    return record;
}

// Takes a chunk out of its system's chunk list and puts it on the deferred release list (back in
// the world's pool once the frame that drew it is done, ReleaseFrameNodes).
void DetachOwnedRecord(OwnedRecord* record)
{
    RemoveFromList((ObjectList*)(&record->owner->chunks), record);
    AppendToList(&g_deferredReleaseListB, record);
}

// Takes the world's first free particle system (of the 0x28 LoadWorld makes) into use: no spawner,
// no particles, never faded, culled by area and by fade distance (both cull modes 2), and adds it to
// its parent (slot 2). Returns it, or 0 when none is free.
WorldListedObject* ResetFirstListedObject(World* self)
{
    WorldListedObject* object = (WorldListedObject*)self->unregisteredListedObjects.head;
    if (object != 0) {
        object->areaCullMode = 2;
        object->fadeCullMode = 2;
        object->spawner = 0;
        object->fadeDistanceFar = PARTICLE_FADE_DISTANCE_NONE;
        object->particleCount = 0;
        object->desc->addToParent(object);
    }
    return object;
}

// Slot 0 of the particle system: puts itself on the world's free list, sets up as a placed object,
// links its chunks through OwnedRecord::next, and is never faded: fade cull mode 2 and the 2-bit
// field at flag bit 40 set to 1 [inference: an unnamed placed-object mode].
void InitWorldListedObject(WorldListedObject* self)
{
    AppendToList(&self->world->unregisteredListedObjects, self);
    InitPlacedObject(self);
    SetListLinkOffset((ObjectList*)&self->chunks, offsetof(OwnedRecord, next));
    // Fade cull mode 2 and the field at bit 40 to 1, set together in a copy of the flags.
    u64 flags = self->flags;
    flags &= ~(3ULL << 28);
    flags |= 2ULL << 28;
    flags &= ~PLACED_FLAG_GROUP_MODE_MASK;
    self->fadeDistanceFar = PARTICLE_FADE_DISTANCE_NONE;
    flags |= PLACED_FLAG_GROUP_FORCE_ON;
    self->flags = flags;
}

// Slot 6 (registerInWorld) of the particle system: moves itself from the world's free list to the
// list in use (the one ReleaseWorldListedObject takes it out of) and registers the placed object.
void LeaveWorldLists(WorldListedObject* self)
{
    RemoveFromList(&self->world->unregisteredListedObjects, self);
    AppendToList(&self->world->registeredListedObjects, self);
    RegisterPlacedObject(self);
}

// Slot 7 (unregisterFromWorld) of the particle system: detaches every chunk, moves itself from the
// world's list in use to the deferred release list (back on the free list once the frame that drew
// it is done, ReleaseFrameNodes) and unregisters it.
void ReleaseWorldListedObject(WorldListedObject* self)
{
    ViewListWalk walk(&self->chunks);
    OwnedRecord* record;
    while ((record = (OwnedRecord*)walk.Next()) != 0) {
        DetachOwnedRecord(record);
    }
    RemoveFromList(&self->world->registeredListedObjects, self);
    AppendToList(&g_deferredReleaseListA, self);
    UnregisterPlacedObject(self);
}

// Binds the texture record of the key (the first record when none has it) and, when the system
// has no colors yet, takes the record's four bytes from 0x04 halved as its one color; then
// rebuilds its texture frames.
void AssignAnimRecord(WorldListedObject* self, s32 key)
{
    AnimRecord* record = FindAnimRecord(key);
    self->textureRecord = record;
    if (record == 0) {
        self->textureRecord = g_animRecords;
    }
    if (self->colorCount == 0) {
        self->colorCount = 1;
        s32 i = 0;
        u8* dst = self->colors[0];
        do {
            u8* recordBytes = (u8*)self->textureRecord + i;
            dst[i] = (u8)((recordBytes[4] + 1) >> 1);
            i++;
        } while (i < 4);
    }
    RebuildAnimRecordEntries(self);
}

// Rebuilds the system's texture frames from its texture record's table: one TEX0_1 write per
// texture (the frames of its sprite animation), their count rounded up to a power of two (below
// PARTICLE_TEXTURE_FRAME_LIMIT) by writing the first textures twice, so that a frame index wraps
// by masking (the microprograms' AND with count - 1). Runs when the record is bound
// (AssignAnimRecord) and when the camera's areas change (UpdateMatchingListedObjects).
void RebuildAnimRecordEntries(WorldListedObject* self)
{
    TextureTable* table = self->textureRecord->elems;
    s32 count = 1;
    s32 duplicates = 0;
    s32 bits = table->entryCount >> 1;
    s32 entryCount;
    s32 i;
    TextureRegWrite* write;

    // The smallest power of two not below the entry count, kept under the limit.
    while (bits != 0) {
        bits >>= 1;
        count <<= 1;
    }
    count = count << (count < table->entryCount);
    while (count >= PARTICLE_TEXTURE_FRAME_LIMIT) {
        count >>= 1;
    }
    entryCount = table->entryCount;
    if (entryCount < count) {
        duplicates = count - table->entryCount;
    }
    self->frameCount = count;
    // One TEX0 write per entry; the first entries are written twice to fill the count.
    write = self->frames;
    for (i = 0; i < entryCount; i++) {
        write->value = GetTextureRegisterBits(table, i, 0);
        write->reg = GS_TEX0_1;
        if (i < duplicates) {
            write[1] = *write;
            write++;
        }
        write++;
    }
}

// Copies a spawn record's look into the particle system: sprite kind, stretch, colors (halved,
// last first), texture record, the rate its texture frames run at, and the three curves of the
// fraction of life remapped to a particle's age (t = age / life). The system is moving
// (PARTICLE_MOTION_MOVING, taking the record's velocity step) unless the record says still or
// curved, or has no acceleration, drag or swirl, when it is still.
void ApplyLookSourceToListedObject(WorldListedObject* self, LookSource* src)
{
    LookSourceTail* tail = &src->tail;
    self->spriteKind = src->tail.spriteKind;
    self->stretchScale = src->tail.stretchScale;
    self->colorCount = src->tail.colorCount;
    // The colors, halved, last first.
    for (s32 i = 0; i < self->colorCount; i++) {
        s32 colorIndex = self->colorCount - i - 1;
        for (s32 j = 0; j < 4; j++) {
            self->colors[colorIndex][j] = ((src->tail.colors + i * 4)[j] + 1) >> 1;
        }
    }
    self->pairedColors = src->tail.pairedColors;
    AssignAnimRecord(self, tail->textureKey);
    // With several texture frames: a rate to run through them all once in frameCycleTime, or once
    // over the life, or else the record's frame curve as it is.
    FillMemory(&self->frameCurve, 0, sizeof(self->frameCurve));
    s32 registerCount = self->frameCount;
    if (registerCount >= 2) {
        if (tail->frameCycleTime != 0.0f) {
            self->frameRate = (f32)registerCount / tail->frameCycleTime;
        } else if (tail->framesOverLife != 0) {
            self->frameRate = (f32)registerCount / src->life;
        } else {
            self->frameCurve = tail->frameCurve;
        }
    }
    RemapQuadraticParameter(&src->opacityCurve, 1.0f / src->life, 0.0f, (Vec3*)self->opacityCurve);
    RemapQuadraticParameter(&src->tail.sizeCurve, 1.0f / src->life, 0.0f, (Vec3*)self->sizeCurve);
    RemapQuadraticParameter(&src->tail.colorWeightCurve, 1.0f / src->life, 0.0f, (Vec3*)self->colorWeightCurve);
    // A record that neither accelerates, drags nor swirls gives still particles; a moving system
    // takes the record's velocity step.
    s32 sourceMode = src->tail.motionMode;
    self->motionMode = sourceMode;
    s32 still = 0;
    if (sourceMode == PARTICLE_MOTION_MOVING) {
        s32 unaccelerated = 0;
        if (__builtin_fabsf(Vu0::ToFloatMoved(Vu0::Q(src->acceleration))) < 0.0001f
            && __builtin_fabsf(Vu0::ToFloatY(Vu0::Q(src->acceleration))) < 0.0001f
            && __builtin_fabsf(Vu0::ToFloatZ(Vu0::Q(src->acceleration))) < 0.0001f) {
            unaccelerated = 1;
        }
        if (unaccelerated && src->drag == 0.0f && src->swirlRate == 0.0f) {
            still = 1;
        }
    }
    if (still) {
        self->motionMode = PARTICLE_MOTION_STILL;
    }
    FillMemory(self->velocityStep, 0, sizeof(self->velocityStep));
    if (self->motionMode == PARTICLE_MOTION_MOVING) {
        FillVelocityStep(self->velocityStep, src);
    }
}

// Slot 17 of the particle system: the placed-object update, then it takes itself out of its
// parent (slot 3) when its texture record is not drawn in the camera's areas.
void UpdateWorldListedObject(WorldListedObject* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    ResetRootRestFrames(self);
    u32 recordMask = self->textureRecord->maskC;
    u32 areaMask = g_camera->areaMask;
    s32 inArea = 0;
    if ((recordMask & ANIM_RECORD_ALL_AREAS) != 0 || (areaMask & recordMask) == areaMask)
        inArea = 1;
    if (inArea == 0)
        self->desc->removeFromParent(self);
}

// Slot 23 (addListener) of the particle system: src hears its notices (an effect spawner lets go
// of it when it ends, ReleaseEffectSpawnerHeld) and, when src is an effect spawner, becomes its
// spawner, whose fade distance it takes; a shared spawner (one with feeders, each drawing the same
// particles at its own frame, WriteListedObjectParticlePacket) turns off the area and fade culling.
void CopyWorldListedObject(WorldListedObject* self, BaseObject* src)
{
    AddObjectListener(self, src);
    if (IsObjectOfKind(src, CLASS_EFFECT_SPAWNER) != 0) {
        EffectSpawner* from = (EffectSpawner*)src;
        self->spawner = from;
        self->fadeDistanceFar = from->fadeDistanceFar;
        if (IsListEmpty(&from->feeders) == 0) {
            self->areaCullMode = 0;
            self->fadeCullMode = 0;
        }
    }
}

// Runs the microprogram at 0x10 over count particles (Vu0::ParticleFilter): a particle whose end
// time (vel.w) has passed is dropped; the others are packed down in all three arrays with the
// microprogram's results, the velocity carried through the step matrix (BuildVelocityStepMatrix)
// and the position moved by it times dt, a spinning sprite's angle (looks w) advanced by its turn
// rate (z), and the two bounds come back updated. Returns how many were dropped.
s32 FilterParticleVerticesVu0(const f32* stepMatrix, u128 dtBits, Vec4* pos, Vec4* vel, Vec4* looks, s32 count, s32 mode,
                              void* lowBound, void* highBound)
{
    s32 kept = -1;
    s32 dropped = 0;
    f32 now = g_gameTime;
    Vu0::ParticleFilter::Start(*(u128*)stepMatrix, *(u128*)(stepMatrix + 4), *(u128*)(stepMatrix + 8), *(u128*)(stepMatrix + 12), dtBits,
                               *(u128*)lowBound, *(u128*)highBound, *(u128*)vel, *(u128*)pos);
    for (s32 i = 0; i < count; i++) {
        if (vel[i].w <= now) {
            dropped++;
            Vu0::ParticleFilter::Wait();
        } else {
            kept++;
            looks[kept] = looks[i];
            if (mode == PARTICLE_SPRITE_SPINNING) {
                looks[kept].w = WrapAngle(looks[i].w + looks[i].z * Vu0::ToFloatMoved(dtBits));
            }
            Vu0::ParticleFilter::Wait();
            Vu0::ParticleFilter::Results(*(u128*)&vel[kept], *(u128*)&pos[kept]);
        }
        Vu0::ParticleFilter::Next(*(u128*)&vel[i + 1], *(u128*)&pos[i + 1]);
    }
    Vu0::ParticleFilter::Bounds(*(u128*)lowBound, *(u128*)highBound);
    return dropped;
}

// The system's sprite kind, read into the caller's variable.
static inline void GetSpriteKind(const WorldListedObject* self, s32* mode)
{
    *mode = self->spriteKind;
}

// Starts the transfer of the three arrays of a bank of count points into the scratchpad.
static inline void SendPointsToScratchpad(Vec4* points, s32 count)
{
    StartToSprChain(count * 16, points, count * 16, points + PARTICLE_CHUNK_VELOCITIES, count * 16, points + PARTICLE_CHUNK_LOOKS, 0, 0);
}

// Steps a moving system's particles: each chunk's three arrays go to the scratchpad (the next
// chunk's are sent while this one's are filtered), FilterParticleVerticesVu0 drops the expired
// particles and moves the rest (velocity through the system's velocity step, then position plus
// velocity times dt) into the chunk's other bank with the bounds updated, and an emptied chunk is
// detached. With no particle left the system ends itself (slot 3); otherwise its center and
// radius are set from the bounds.
void StepListedObjectParticles(WorldListedObject* self, f32 dt)
{
    Quadratic16 lo = {{F32_MAX}, F32_MAX, F32_MAX, 0.0f};
    Quadratic16 hi = {{-F32_MAX}, -F32_MAX, -F32_MAX, 0.0f};
    Vec4 stepMatrix[4];
    // Walk the chunks with a registered list walk; the first one's arrays go to the scratchpad
    // ahead of the loop.
    ViewListWalk walk(&self->chunks);
    BuildVelocityStepMatrix((VelocityStep*)self->velocityStep, dt, (f32*)stepMatrix);
    OwnedRecord* record = (OwnedRecord*)walk.Next();
    Vec4* points = record->points[record->bank];
    SendPointsToScratchpad(points, record->count);
    while (record != 0) {
        // Wait for this record's transfer, and start the next record's into the other half.
        DmaChannel* channel = g_toSprChannel;
        WaitDmaChannel(channel, 0, 0);
        g_sprTransferIndex = 1 - g_sprTransferIndex;
        SprTransfer* transfer = &g_sprTransfers[g_sprTransferIndex];
        transfer->state = SPR_TRANSFER_WORKING;
        OwnedRecord* next = (OwnedRecord*)walk.Next();
        if (next != 0) {
            points = next->points[next->bank];
            SendPointsToScratchpad(points, next->count);
        }
        // Filter this record's particles, and send the survivors back into its other bank.
        u128 dtScalar = Vu0::ScalarInGpr(dt);
        s32 mode;
        GetSpriteKind(self, &mode);
        s32 dropped = FilterParticleVerticesVu0((const f32*)stepMatrix, dtScalar, (Vec4*)SprBlock::Of(0), (Vec4*)SprBlock::Of(1), (Vec4*)SprBlock::Of(2),
                                                record->count, mode, &lo, &hi);
        s32 otherBank = (record->bank + 1) & 1;
        points = record->points[otherBank];
        StartFromSprChain(points, points + PARTICLE_CHUNK_VELOCITIES, points + PARTICLE_CHUNK_LOOKS, 0);
        record->count -= dropped;
        self->particleCount -= dropped;
        if (record->count <= 0) {
            DetachOwnedRecord(record);
        } else {
            record->bank = otherBank;
        }
        record = next;
    }
    // No particles left: the object ends; otherwise the bounds give its center and radius.
    if (self->particleCount <= 0) {
        self->desc->removeFromParent(self);
    } else {
        Vec4 center;
        Vu0::Q(center) = Vu0::MulXSum(Vu0::Q(lo), Vu0::Scalar(0.5f), Vu0::Q(hi), Vu0::Scalar(0.5f));
        self->desc02()->setPosition(self, &center);
        self->extentRadius = self->boundRadius = Vu0::Distance(center, *(Vec4*)&hi);
    }
}

// One entry of a chunk's extra record: the position and velocity a curved particle's segment ends on.
struct VecPair { Vec4 a; Vec4 b; };

// Class 0x4D's move slot. A moving system steps its particles (StepListedObjectParticles).
// Otherwise each chunk's live particles are copied from the bank in use to the other, closing
// the gaps of the particles whose end time has come: a still system's particle moves by its
// velocity, a curved one's along its Hermite segment (its extra pair moves down with it); the
// w's and the look follow, the angle advanced for spinning sprites. The chunk then switches
// banks, or is detached when empty. The system's center and radius are set from the particles'
// bounds, or the system is removed when it has none left.
void MoveWorldListedObject(WorldListedObject* self, f32 dt)
{
    if (self->motionMode == PARTICLE_MOTION_MOVING) {
        StepListedObjectParticles(self, dt);
        return;
    }
    Quadratic16 lo = {{F32_MAX}, F32_MAX, F32_MAX, 0.0f};
    Quadratic16 hi = {{-F32_MAX}, -F32_MAX, -F32_MAX, 0.0f};
    ViewListWalk walk(&self->chunks);
    OwnedRecord* node = (OwnedRecord*)walk.Next();
    while (node != 0) {
        Vec4* from = node->points[node->bank];
        s32 kept = 0;
        s32 removed = 0;
        s32 otherBank = (node->bank + 1) & 1;
        Vec4* to = node->points[otherBank];
        // Copy each live point to the other bank, moved for the step; a point whose time is up is
        // dropped.
        for (s32 j = 0; j < node->count; j++) {
            Vec4* pos = &from[j];
            Vec4* vel = &from[PARTICLE_CHUNK_VELOCITIES + j];
            Vec4* newPos = &to[kept];
            Vec4* newVel = &to[PARTICLE_CHUNK_VELOCITIES + kept];
            f32 end = vel->w;
            if (end <= g_gameClock.time) {
                removed++;
                continue;
            }
            switch (self->motionMode) {
            case PARTICLE_MOTION_STILL: {
                Vu0::Vec velocity = Vu0::Vec::Of(*vel);
                *(Vu0::Vec*)newVel = velocity;
                *(Vu0::Vec*)newPos = Vu0::MulAddX(Vu0::Vec::Of(*pos), velocity, Vu0::Vec::Scalar(dt));
                break;
            }
            case PARTICLE_MOTION_CURVED: {
                end -= g_gameClock.time;
                EvaluateHermiteVectorSegment(end, end <? dt, 1.0f, pos, vel, &node->secondEnds[j].a, &node->secondEnds[j].b, newPos, newVel, 0);
                if (kept != j) {
                    node->secondEnds[kept] = node->secondEnds[j];
                }
                break;
            }
            }
            newPos->w = pos->w;
            newVel->w = vel->w;
            Vec4* look = &from[PARTICLE_CHUNK_LOOKS + j];
            Vec4* newLook = &to[PARTICLE_CHUNK_LOOKS + kept];
            *newLook = *look;
            if (self->spriteKind == PARTICLE_SPRITE_SPINNING) {
                newLook->w = WrapAngle(look->w + look->z * dt);
            }
            Vu0::Q(lo) = Vu0::Min(Vu0::Q(lo), Vu0::Q(*newPos));
            Vu0::Q(hi) = Vu0::Max(Vu0::Q(hi), Vu0::Q(*newPos));
            kept++;
        }
        node->count -= removed;
        self->particleCount -= removed;
        if (node->count <= 0) {
            DetachOwnedRecord(node);
        } else {
            node->bank = otherBank;
        }
        node = (OwnedRecord*)walk.Next();
    }
    // No points left: the object ends; otherwise the bounds give its center and radius.
    if (self->particleCount <= 0) {
        self->desc->removeFromParent(self);
    } else {
        Vec4 center;
        Vu0::Q(center) = Vu0::MulXSum(Vu0::Q(lo), Vu0::Scalar(0.5f), Vu0::Q(hi), Vu0::Scalar(0.5f));
        self->desc02()->setPosition(self, &center);
        self->extentRadius = self->boundRadius = Vu0::Distance(center, *(Vec4*)&hi);
    }
}

struct ScaledBlockSource { u8 pad[0x40]; f32 scale; };

// Slot 37 (draw) of the particle system: queues the deferred request that draws its particles in
// draw group 15 (WriteListedObjectParticlePacket), with the fade the caller gives (1.0 without one).
void SubmitWorldListedObjectBlock(WorldListedObject* owner, void* camera, ScaledBlockSource* src)
{
    ParticleDrawRequest request;
    FillMemory(&request, 0, sizeof(request));
    request.group = PARTICLE_DRAW_GROUP;
    request.fn = WriteListedObjectParticlePacket;
    request.zero = 0;
    if (src != 0) {
        request.fade = src->scale;
    } else {
        request.fade = 1.0f;
    }
    request.owner = owner;
    QueueDeferredRequest((DeferredRequest*)&request);
}

// A matrix copied as four quadwords.
struct Mat4x4Copy { u128 r[4]; };
// A feeder of a shared spawner as WriteListedObjectParticlePacket draws at it: its spawn record, whose
// target (0x7C) gives the frame.
struct ViewedPartRecord { u8 pad0[0x7C]; PlacedObject* frame; };
struct ViewedPart : PlacedObject { ViewedPartRecord* rec; };
// A matrix the particles are drawn at and its fade (0x50 bytes, AllocateBackMemory).
struct ViewedFrame { f32 m[4][4]; f32 fade; u8 pad44[0x50 - 0x44]; };

// The deferred draw of a particle system's particles: the frames to draw them at (each feeder of
// a shared spawner in view, or one identity frame: the particles are in world space), then one VIF
// packet per chunk: the shared words for the first two, and for each frame its matrix, fade, the
// chunk's three arrays and the MSCAL of its sprite kind's microprogram, which turns each particle
// into a textured four-vertex strip (src/vu/alternate.vsm).
void WriteListedObjectParticlePacket(void* self)
{
    ParticleDrawRequest* request = (ParticleDrawRequest*)self;
    ViewedFrame identityFrame;
    ViewedFrame* frames;
    s32 count;
    PushBackMemoryMark();
    WorldListedObject* owner = (WorldListedObject*)request->owner;
    // The frames to draw at: each object of the spawner's list that is in this area, attached, in
    // view and not faded out; or one identity frame.
    if (owner->spawner != 0 && IsListEmpty(&owner->spawner->feeders) == 0) {
        count = 0;
        ViewListWalk walk(&owner->spawner->feeders);
        frames = (ViewedFrame*)AllocateBackMemory(CountListItems(&owner->spawner->feeders) * sizeof(ViewedFrame));
        ViewedFrame* out = frames;
        ViewedPart* part;
        while ((part = (ViewedPart*)walk.Next()) != 0) {
            if ((part->visibilityMask & g_camera->areaMask) == g_camera->areaMask && IsObjectAttached(part)) {
                Vec4 pos;
                Mat3 rot;
                if (part->rec->frame != 0) {
                    pos = part->rec->frame->worldPos;
                    rot = part->rec->frame->worldRot;
                } else {
                    pos = part->worldPos;
                    if (part->parent != 0)
                        rot = ((PlacedObject*)part->parent)->worldRot;
                    else
                        rot = g_identityMatrix;
                }
                f32 radius = owner->boundRadius;
                Camera* camera = g_camera;
                u128 toCenter = Vu0::Sub(Vu0::Add(Vu0::Rotate(rot, Vu0::Vec::Of(owner->pos)), Vu0::Vec::Of(pos)), Vu0::Vec::Of(camera->position)).q;
                // Drawn when the bounding sphere is inside the three side planes and not faded out.
                u128 ones = Vu0::Ones();
                if ((Vu0::PlaneSigns(Vu0::Q(camera->planes[0]), Vu0::Q(camera->planes[1]), Vu0::Q(camera->planes[2]), toCenter, ones, Vu0::Scalar(radius)) ^ 0xF0) == 0) {
                    if (ComputeCameraDistanceFade(camera, toCenter, &out->fade, radius, part->fadeDistanceFar) != 0) {
                        BuildMatrixFromRotationAndTranslation(&pos, &rot, (Mat4A*)out);
                        out++;
                        count++;
                    }
                }
            }
        }
        if (count == 0) {
            PopBackMemoryMark();
            return;
        }
    } else {
        frames = &identityFrame;
        count = 1;
        *(Mat4x4Copy*)identityFrame.m = *(const Mat4x4Copy*)&g_identityMatrix4.m;
        identityFrame.fade = request->fade;
    }
    // One packet per chunk; the first two (one for each half of VU memory) also carry the shared
    // words: the projection, the time, the colors, the curves and the texture frames.
    s32 sent = 0;
    BeginDmaTag(&g_vifPacketWriter);
    ViewListWalk walk(&owner->chunks);
    OwnedRecord* record;
    while ((record = (OwnedRecord*)walk.Next()) != 0) {
        FlipVifBaseOffset();
        if (sent++ < 2) {
            f32* viewParams;
            s32* drawParams;
            ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, 1, PARTICLE_VU_VIEW, 0, (u8**)&viewParams);
            Camera* camera = g_camera;
            viewParams[0] = camera->projection.m[0][0];
            viewParams[1] = camera->projection.m[1][1];
            viewParams[2] = owner->stretchScale;
            viewParams[3] = g_gameClock.time;
            ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, 1, PARTICLE_VU_DRAW, 0, (u8**)&drawParams);
            drawParams[0] = 0;
            if (owner->pairedColors != 0)
                drawParams[0] |= 1;
            drawParams[1] = owner->colorCount;
            drawParams[2] = owner->frameCount;
            *(f32*)&drawParams[3] = g_gameClock.step;
            // The colors end where the GS state packet starts.
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V4_8, owner->colorCount, (u32*)owner->colors, PARTICLE_VU_GS_STATE - owner->colorCount);
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V3_32, 1, (u32*)owner->opacityCurve, PARTICLE_VU_CURVES);
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V3_32, 1, (u32*)owner->sizeCurve, PARTICLE_VU_CURVES + 1);
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V3_32, 1, (u32*)&owner->frameCurve, PARTICLE_VU_CURVES + 2);
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V3_32, 1, (u32*)owner->colorWeightCurve, PARTICLE_VU_CURVES + 3);
            // An additive anim record blends with the second state packet.
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V4_32, 4, (u32*)((owner->textureRecord->flags & ANIM_RECORD_FLAG_ADDITIVE) != 0 ? g_alphaStatePacket2 : g_alphaStatePacket1), PARTICLE_VU_GS_STATE);
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, owner->frameCount, owner->frames, PARTICLE_VU_TEXTURE_FRAMES, 0);
        }
        // The record's layout in VU memory: where its points start, where the microprogram's
        // output (10 quadwords a point) starts, and the point count.
        Vec4* points = record->points[record->bank];
        u16 layout[3];
        layout[0] = PARTICLE_VU_POINTS;
        layout[1] = record->count * 10 + PARTICLE_VU_POINTS;
        layout[2] = record->count;
        CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V3_16, 1, (u32*)layout, PARTICLE_VU_LAYOUT);
        // For each frame: its matrix and fade, the record's point arrays, and the microprogram of the
        // particle mode.
        for (s32 i = 0; i < count; i++) {
            ViewedFrame* frame = &frames[i];
            Vec4 fade;
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V4_32, 4, (u32*)frame, PARTICLE_VU_FRAME);
            fade.x = frame->fade;
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V4_32, 1, (u32*)&fade, PARTICLE_VU_FADE);
            // Each point's three vectors go into a 10-quadword slot.
            WriteVifStcycl(&g_vifPacketWriter, 1, 10);
            if (owner->spriteKind == PARTICLE_SPRITE_STRETCHED)
                WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, record->count, points + PARTICLE_CHUNK_VELOCITIES, layout[0] + 1, 0);
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, record->count, points + PARTICLE_CHUNK_LOOKS, layout[0] + 2, 0);
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, record->count, points, layout[0] + 3, 0);
            WriteVifStcycl(&g_vifPacketWriter, 1, 1);
            switch (owner->spriteKind) {
            case PARTICLE_SPRITE_PLAIN:
                WriteVifMscal(&g_vifPacketWriter, g_listedParticleProgram0);
                break;
            case PARTICLE_SPRITE_STRETCHED:
                WriteVifMscal(&g_vifPacketWriter, g_listedParticleProgram1);
                break;
            case PARTICLE_SPRITE_SPINNING:
                WriteVifMscal(&g_vifPacketWriter, g_listedParticleProgram2);
                break;
            }
            WriteVifFlush(&g_vifPacketWriter);
        }
    }
    CloseDmaTag(&g_vifPacketWriter);
    PopBackMemoryMark();
}

// When the camera's areas change (a nonzero mask): rebuilds the texture frames of every particle
// system in use whose texture record is drawn in those areas.
void UpdateMatchingListedObjects(s32 mask)
{
    WorldListedObject* object;
    s32 recordMask;
    s32 inArea;
    ListFrame unusedFrame;

    if (mask != 0) {
        object = (WorldListedObject*)g_currentWorld->registeredListedObjects.head;

        if (object != 0) {
            do {
                recordMask = object->textureRecord->maskC;
                inArea = 0;
                if ((recordMask & ANIM_RECORD_ALL_AREAS) != 0 || (mask & recordMask) == mask) {
                    inArea = 1;
                }
                if (inArea) {
                    RebuildAnimRecordEntries(object);
                }
                object = object->next;
            } while (object != 0);
        }
    }
}
