// SPDX-License-Identifier: CC0-1.0
// The world-listed objects, 0x139B70 to 0x13B4C0 (its .rodata from 0x249D64, its .data from
// 0x261314): the two alpha state packets (BuildAlphaStatePacket, InitAlphaStatePackets), the
// owned records and the class 0x4D objects on the world's lists, their look, particles and
// packets. Its end is child_group_object.cpp's proved start; its start is not proved by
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
#include "functions/warp_menu.h"
#include "functions/world_contacts.h"
#include "functions/world_listed_object.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/pooled_object.h"
#include "contact_parts.h"
#include "spr_block.h"
#include "dma_channel.h"
#include "gs_registers.h"
#include "class_id.h"

// The world-listed object's mode (WorldListedObject::mode): how its particles move each frame.
enum ListedObjectMode {
    LISTED_MODE_MOVING = 0,     // stepped by the source's spin and drag (StepListedObjectParticles)
    LISTED_MODE_STILL = 1,      // each point moves by its own velocity
    LISTED_MODE_CURVED = 2,     // each point follows a Hermite curve kept in its record's extra record
};

// A bank of an owned record's points (OwnedRecord::points) holds three arrays of
// OWNED_RECORD_CAPACITY vectors: the positions, the velocities (w: the time the point ends) and
// the spins (z: the turn rate, w: the angle).
#define OWNED_RECORD_CAPACITY 0x2C
#define OWNED_RECORD_VELOCITIES OWNED_RECORD_CAPACITY
#define OWNED_RECORD_SPINS (2 * OWNED_RECORD_CAPACITY)

// The listed object's particle mode (WorldListedObject::particleMode, from its look source): the
// microprogram that draws its particles.
enum ListedParticleMode {
    LISTED_PARTICLE_PLAIN = 0,
    LISTED_PARTICLE_STRETCHED = 1,  // the velocities are sent too [inference: drawn along them]
    LISTED_PARTICLE_SPINNING = 2,   // each spin's angle turns by its rate every step
};

// The size of the extra record a curved object's owned record carries (World::renderSlotPool).
#define OWNED_RECORD_EXTRA_SIZE 0x580
// The far fade distance a listed object starts with: never faded.
#define LISTED_FADE_DISTANCE_NONE 1e10f
// The texture register writes a listed object keeps at most (WorldListedObject::regs).
#define LISTED_TEXTURE_REGISTER_LIMIT 0x20

// The VIF unpack formats the particle packet uses (four or three components of 32, 16 or 8 bits).
enum ListedVifUnpackFormat {
    VIF_UNPACK_V3_32 = 0x8,
    VIF_UNPACK_V3_16 = 0x9,
    VIF_UNPACK_V4_32 = 0xC,
    VIF_UNPACK_V4_8 = 0xE,
};

// The particle microprograms' VU memory (quadword addresses), as WriteListedObjectParticlePacket fills it.
enum ListedVuAddress {
    LISTED_VU_LAYOUT = 0x00,            // the points' start, the output's start, the count
    LISTED_VU_CURVES = 0x01,            // the four quadratic curves (curve2F0, curve2E0, q300, curve310)
    LISTED_VU_VIEW = 0x05,              // the projection's x and y scales, f61C, the time
    LISTED_VU_DRAW = 0x06,              // paired colours, colour count, register count, the frame step
    LISTED_VU_FRAME = 0x07,             // the matrix of the frame drawn at
    LISTED_VU_FADE = 0x0B,              // its fade
    LISTED_VU_TEXTURE_REGISTERS = 0x0F, // the texture register writes
    LISTED_VU_GS_STATE = 0x30,          // the GS state packet (the colours end here)
    LISTED_VU_POINTS = 0x34,            // the points
};

// AnimRecord::flags bit: its particles are drawn additively (g_alphaStatePacket2).
#define ANIM_RECORD_FLAG_ADDITIVE 0x1

// The deferred draw request SubmitWorldListedObjectBlock queues for WriteListedObjectParticlePacket
// (an entry of g_deferredRequests).
struct DeferredRadiusRequest {
    void (*fn)(void* self);     // 0x00: the draw function
    s32 zero;                   // 0x04
    s32 group;                  // 0x08: the group the request is drawn in (a row of g_groupMarkers)
    u8 pad0[0x50 - 0x0C];
    f32 fade;                   // 0x50: the fade the single identity frame is drawn with
    u8 pad1[0x60 - 0x54];
    void* owner;                // 0x60: the world-listed object
    u8 pad2[0x80 - 0x64];
};
typedef char check_DeferredRadiusRequest[sizeof(DeferredRadiusRequest) == 0x80 ? 1 : -1];

// The draw group of the listed objects' particle packets [inference: drawn late, with the blended effects].
#define LISTED_PARTICLE_DRAW_GROUP 0xF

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
s32 ComputeCameraDistanceFade(Camera* self, u128 d, f32* fade, f32 radius, f32 x);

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

// Takes a cleared record from the world's pool for the object (plus a cleared extra record when
// it is curved) and links it into the object's member list; 0 when a pool is empty.
OwnedRecord* AcquireOwnedRecord(WorldListedObject* owner)
{
    OwnedRecord* record = (OwnedRecord*)PopFreeSlot(&owner->world->listedRecordPool);
    if (!record) {
        return 0;
    }
    FillMemory(record, 0, sizeof(OwnedRecord));
    if (owner->mode != LISTED_MODE_CURVED) {
        record->owner = owner;
    } else {
        void* extra = PopFreeSlot(&owner->world->renderSlotPool);
        record->extraRecord = extra;
        if (extra) {
            FillMemory(extra, 0, OWNED_RECORD_EXTRA_SIZE);
            record->owner = owner;
        } else {
            // No extra record left: the main one goes back too.
            PushFreeSlot(&owner->world->listedRecordPool, record);
            return 0;
        }
    }
    AppendToList((ObjectList*)&owner->members, record);
    return record;
}

// Takes a record out of its owner's member list and puts it on the deferred release list.
void DetachOwnedRecord(OwnedRecord* record)
{
    RemoveFromList((ObjectList*)(&((WorldListedObject*)record->owner)->members), record);
    AppendToList(&g_deferredReleaseListB, record);
}

// Takes the world's first unregistered listed object back into use: no source, no particles, never
// faded, culled by area and by fade distance (both cull modes 2), and adds it to its parent (slot
// 2). Returns it, or 0 when there is none.
WorldListedObject* ResetFirstListedObject(World* self)
{
    WorldListedObject* object = (WorldListedObject*)self->unregisteredListedObjects.head;
    if (object != 0) {
        object->areaCullMode = 2;
        object->fadeCullMode = 2;
        object->source = 0;
        object->fadeDistanceFar = LISTED_FADE_DISTANCE_NONE;
        object->particleCount = 0;
        object->desc->addToParent(object);
    }
    return object;
}

// Slot 0 of the world-listed object: puts itself on the world's unregistered list, sets up as a
// placed object, links its owned records through OwnedRecord::next, and is never faded: fade cull
// mode 2 and the 2-bit field at flag bit 40 set to 1 [inference: an unnamed placed-object mode].
void InitWorldListedObject(WorldListedObject* self)
{
    AppendToList(&self->world->unregisteredListedObjects, self);
    InitPlacedObject(self);
    SetListLinkOffset((ObjectList*)&self->members, (s32)&((OwnedRecord*)0)->next);
    // Fade cull mode 2 and the field at bit 40 to 1, built in a copy of the flags (the bitfield
    // stores, tried, reload the flags between the two fields).
    u64 flags = self->flags;
    flags &= ~(3ULL << 28);
    flags |= 2ULL << 28;
    flags &= ~(3ULL << 40);
    self->fadeDistanceFar = LISTED_FADE_DISTANCE_NONE;
    flags |= 1ULL << 40;
    self->flags = flags;
}

// Slot 6 of the world-listed object: moves itself from the world's unregistered list to the
// registered one (the one ReleaseWorldListedObject takes it out of) and registers the placed object.
void LeaveWorldLists(WorldListedObject* self)
{
    RemoveFromList(&self->world->unregisteredListedObjects, self);
    AppendToList(&self->world->registeredListedObjects, self);
    RegisterPlacedObject(self);
}

// Slot 7 of the world-listed object: detaches every record it owns, moves itself from the world's
// registered list to the deferred release list and unregisters it.
void ReleaseWorldListedObject(WorldListedObject* self)
{
    ViewListWalk walk(&self->members);
    OwnedRecord* record;
    while ((record = (OwnedRecord*)walk.Next()) != 0) {
        DetachOwnedRecord(record);
    }
    RemoveFromList(&self->world->registeredListedObjects, self);
    AppendToList(&g_deferredReleaseListA, self);
    UnregisterPlacedObject(self);
}

// Binds the animation record of the key (the first record when none has it) and, when the object
// has no colours yet, takes the record's four bytes from 0x04 halved as its one colour; then
// rebuilds its texture registers.
void AssignAnimRecord(WorldListedObject* self, s32 key)
{
    AnimRecord* record = FindAnimRecord(key);
    self->flagRecord = record;
    if (record == 0) {
        self->flagRecord = g_animRecords;
    }
    if (self->colorCount == 0) {
        self->colorCount = 1;
        s32 i = 0;
        u8* dst = self->color[0];
        do {
            u8* recordBytes = (u8*)self->flagRecord + i;
            dst[i] = (u8)((recordBytes[4] + 1) >> 1);
            i++;
        } while (i < 4);
    }
    RebuildAnimRecordEntries(self);
}

// Rebuilds the object's texture register writes from its anim record's texture table: one TEX0_1
// write per texture, the register count rounded up to a power of two (below
// LISTED_TEXTURE_REGISTER_LIMIT) by writing the first textures twice. Runs when the record is
// bound (AssignAnimRecord) and when the camera's areas change (UpdateMatchingListedObjects).
void RebuildAnimRecordEntries(WorldListedObject* self)
{
    TextureTable* table = self->flagRecord->elems;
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
    while (count >= LISTED_TEXTURE_REGISTER_LIMIT) {
        count >>= 1;
    }
    entryCount = table->entryCount;
    if (entryCount < count) {
        duplicates = count - table->entryCount;
    }
    self->regCount = count;
    // One register write per entry; the first entries are written twice to fill the count.
    write = self->regs;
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

// The part of the record from +0x120 that ApplyLookSourceToListedObject reads through one pointer.
struct LookSourceTail {
    u8 pad00[0x10];
    s32 still;          // 0x130
    s32 anim;           // 0x134: the anim record's key (AssignAnimRecord)
    u8 pad18[0x20 - 0x18];
    Vec3 curve140;      // 0x140: quadratic coefficients (RemapQuadraticParameter)
    u8 pad2C[0x30 - 0x2C];
    Quad16 q150;        // 0x150
    Vec3 curve160;      // 0x160
    u8 pad4C[0x50 - 0x4C];
    s32 rateOverDuration; // 0x170: non-zero: the rate is the register count over the source's duration
    f32 rateSpan;       // 0x174: the time the register count is spread over
    u8 pad58[0x5C - 0x58];
    s32 colorCount;     // 0x17C
    u8* colors;         // 0x180: colorCount colours of four bytes
    s32 pairedColors;   // 0x184: copied to WorldListedObject::pairedColors
    u8 pad68[0x70 - 0x68];
    s32 particleMode;   // 0x190: copied to WorldListedObject::particleMode
    f32 f194;           // 0x194
};

// The record ApplyLookSourceToListedObject copies a world-listed object's look from (an effect spawner's
// +0x2D0), as far as it reads it.
struct LookSource {
    u8 pad00[0xB0];
    Vec4 acceleration;      // 0xB0: FillLookDirectionBlock copies it to the block's 0x10, an effect's
                            // Effect::acceleration (SpawnRecordEffects fills the block at Effect::drag);
                            // the source is still when it, drag and fC4 are 0
    f32 drag;               // 0xC0: copied to the block's 0x00, an effect's Effect::drag
    f32 fC4;                // 0xC4: copied to the block's 0x20 (an effect's 0xD0)
    u8 padC8[0xF4 - 0xC8];
    f32 duration;           // 0xF4: a time the curves and the rate are taken over
    u8 padF8[0x110 - 0xF8];
    Vec3 curve110;          // 0x110: quadratic coefficients (RemapQuadraticParameter)
    u8 pad11C[0x120 - 0x11C];
    LookSourceTail tail;    // 0x120
};

// Copies an effect spawner's look into the listed object: particle mode, colours (halved, last
// first), anim record, a rate to step through the texture registers, and the three quadratic
// curves over the source's duration. The object is moving (LISTED_MODE_MOVING, and takes the
// source's spin block) unless the source is still: flagged so, or with no acceleration, drag
// or fC4.
void ApplyLookSourceToListedObject(WorldListedObject* self, LookSource* src)
{
    LookSourceTail* tail = &src->tail;
    self->particleMode = src->tail.particleMode;
    self->f61C = src->tail.f194;
    self->colorCount = src->tail.colorCount;
    // The colours, halved, last first.
    for (s32 i = 0; i < self->colorCount; i++) {
        s32 colorIndex = self->colorCount - i - 1;
        for (s32 j = 0; j < 4; j++) {
            self->color[colorIndex][j] = ((src->tail.colors + i * 4)[j] + 1) >> 1;
        }
    }
    self->pairedColors = src->tail.pairedColors;
    AssignAnimRecord(self, tail->anim);
    // With several texture registers: a rate to step through them (over the span, or over the
    // duration), or the source's fixed values.
    FillMemory(&self->q300, 0, sizeof(self->q300));
    s32 registerCount = self->regCount;
    if (registerCount >= 2) {
        if (tail->rateSpan != 0.0f) {
            self->registerRate = (f32)registerCount / tail->rateSpan;
        } else if (tail->rateOverDuration != 0) {
            self->registerRate = (f32)registerCount / src->duration;
        } else {
            self->q300 = tail->q150;
        }
    }
    RemapQuadraticParameter(&src->curve110, 1.0f / src->duration, 0.0f, (Vec3*)self->curve2F0);
    RemapQuadraticParameter(&src->tail.curve140, 1.0f / src->duration, 0.0f, (Vec3*)self->curve2E0);
    RemapQuadraticParameter(&src->tail.curve160, 1.0f / src->duration, 0.0f, (Vec3*)self->curve310);
    // A source that neither accelerates nor slows draws its particles still; a moving one takes
    // the source's spin block.
    s32 sourceMode = src->tail.still;
    self->mode = sourceMode;
    s32 still = 0;
    if (sourceMode == LISTED_MODE_MOVING) {
        s32 unaccelerated = 0;
        if (__builtin_fabsf(Vu0::ToFloatMoved(Vu0::Q(src->acceleration))) < 0.0001f
            && __builtin_fabsf(Vu0::ToFloatY(Vu0::Q(src->acceleration))) < 0.0001f
            && __builtin_fabsf(Vu0::ToFloatZ(Vu0::Q(src->acceleration))) < 0.0001f) {
            unaccelerated = 1;
        }
        if (unaccelerated && src->drag == 0.0f && src->fC4 == 0.0f) {
            still = 1;
        }
    }
    if (still) {
        self->mode = LISTED_MODE_STILL;
    }
    FillMemory(self->spin, 0, sizeof(self->spin));
    if (self->mode == LISTED_MODE_MOVING) {
        FillLookDirectionBlock(self->spin, src);
    }
}

// Slot 17 of the world-listed object: the placed-object update, then it takes itself out of its
// parent (slot 3) when its anim record is not drawn in the camera's areas.
void UpdateWorldListedObject(WorldListedObject* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    ClearRootTries(self);
    AnimRecord* record = self->flagRecord;
    Camera* camera = g_camera;
    s32 inArea = 0;
    u32 recordMask = record->maskC;
    u32 areaMask = camera->areaMask;

    if ((recordMask & ANIM_RECORD_ALL_AREAS) != 0 || (areaMask & recordMask) == areaMask)
        inArea = 1;
    if (inArea == 0)
        self->desc->removeFromParent(self);
}

// Slot 23 of the world-listed object: copies as a listener of src and, when src is an effect
// spawner, takes it as its source with its fade distance; a spawner with objects on its list
// (drawn at each of them, WriteListedObjectParticlePacket) turns off the area and fade culling.
void CopyWorldListedObject(WorldListedObject* self, BaseObject* src)
{
    AddObjectListener(self, src);
    if (IsObjectOfKind(src, CLASS_EFFECT_SPAWNER) != 0) {
        EffectSpawner* from = (EffectSpawner*)src;
        self->source = from;
        self->fadeDistanceFar = from->fadeDistanceFar;
        if (IsListEmpty((ObjectList*)from->list314) == 0) {
            self->areaCullMode = 0;
            self->fadeCullMode = 0;
        }
    }
}

// Runs the microprogram at 0x10 over count particles (Vu0::ParticleFilter): a particle whose
// extra.w has passed is dropped, the others are packed down in all three arrays with the
// microprogram's results, and the two bounds come back updated. Returns how many were dropped.
s32 FilterParticleVerticesVu0(const f32* spinMatrix, u128 dtBits, Vec4* pos, Vec4* extra, Vec4* items, s32 count, s32 mode,
                              void* lowBound, void* highBound)
{
    s32 kept = -1;
    s32 dropped = 0;
    f32 now = g_gameTime;
    Vu0::ParticleFilter::Start(*(u128*)spinMatrix, *(u128*)(spinMatrix + 4), *(u128*)(spinMatrix + 8), *(u128*)(spinMatrix + 12), dtBits,
                               *(u128*)lowBound, *(u128*)highBound, *(u128*)extra, *(u128*)pos);
    for (s32 i = 0; i < count; i++) {
        if (extra[i].w <= now) {
            dropped++;
            Vu0::ParticleFilter::Wait();
        } else {
            kept++;
            items[kept] = items[i];
            if (mode == LISTED_PARTICLE_SPINNING) {
                items[kept].w = WrapAngle(items[i].w + items[i].z * Vu0::ToFloatMoved(dtBits));
            }
            Vu0::ParticleFilter::Wait();
            Vu0::ParticleFilter::Results(*(u128*)&extra[kept], *(u128*)&pos[kept]);
        }
        Vu0::ParticleFilter::Next(*(u128*)&extra[i + 1], *(u128*)&pos[i + 1]);
    }
    Vu0::ParticleFilter::Bounds(*(u128*)lowBound, *(u128*)highBound);
    return dropped;
}

// The object's filter mode (particleMode), read into the caller's variable.
static inline void GetParticleMode(const WorldListedObject* self, s32* mode)
{
    *mode = self->particleMode;
}

// Starts the transfer of the three arrays of a bank of count points into the scratchpad.
static inline void SendPointsToScratchpad(Vec4* points, s32 count)
{
    StartToSprChain(count * 16, points, count * 16, points + OWNED_RECORD_VELOCITIES, count * 16, points + OWNED_RECORD_SPINS, 0, 0);
}

// Steps the object's particles: each owned record's three arrays go to the scratchpad (the
// next record's are sent while this one's are filtered), FilterParticleVerticesVu0 drops the
// expired particles and packs the rest into the record's other bank with the bounds updated,
// and an emptied record is detached. With no particle left the object ends itself (slot 3);
// otherwise its centre and radius are set from the bounds.
//
// The bounds are brace-initialised union-first vectors: the union member's CLOBBER orders each
// bound's stores (docs/toolchain/large-functions.md, "A brace initialiser's union member is a
// CLOBBER"). The loop's registers follow from loop.c's count of the body, 97 insns in its first
// pass (docs/toolchain/loops.md, "What loop.c counts"): the channel is read through a local (a
// load and a copy to the argument register), and the mode through GetParticleMode, whose
// out-parameter makes the variable an ADDRESSOF until purge_addressof, after cse1: its read is
// then a copy that loop.c counts and cse2 folds.
void StepListedObjectParticles(WorldListedObject* self, f32 dt)
{
    Quadratic16 lo = {{3.4028235e+38f}, 3.4028235e+38f, 3.4028235e+38f, 0.0f};
    Quadratic16 hi = {{-3.4028235e+38f}, -3.4028235e+38f, -3.4028235e+38f, 0.0f};
    Vec4 spinMatrix[4];
    // Walk the owned records with a registered list walk; the first one's arrays go to the
    // scratchpad ahead of the loop.
    ViewListWalk walk(&self->members);
    TurnMatrixBySpin((EffectSpinRecord*)self->spin, dt, (f32*)spinMatrix);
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
        GetParticleMode(self, &mode);
        s32 dropped = FilterParticleVerticesVu0((const f32*)spinMatrix, dtScalar, (Vec4*)SprBlock::Of(0), (Vec4*)SprBlock::Of(1), (Vec4*)SprBlock::Of(2),
                                                record->count, mode, &lo, &hi);
        s32 otherBank = (record->bank + 1) & 1;
        points = record->points[otherBank];
        StartFromSprChain(points, points + OWNED_RECORD_VELOCITIES, points + OWNED_RECORD_SPINS, 0);
        record->count -= dropped;
        self->particleCount -= dropped;
        if (record->count <= 0) {
            DetachOwnedRecord(record);
        } else {
            record->bank = otherBank;
        }
        record = next;
    }
    // No particles left: the object ends; otherwise the bounds give its centre and radius.
    if (self->particleCount <= 0) {
        self->desc->removeFromParent(self);
    } else {
        Vec4 center;
        Vu0::Q(center) = Vu0::MulXSum(Vu0::Q(lo), Vu0::Scalar(0.5f), Vu0::Q(hi), Vu0::Scalar(0.5f));
        self->desc02()->setPosition(self, &center);
        self->f2A4 = self->boundRadius = Vu0::Distance(center, *(Vec4*)&hi);
    }
}

// One entry of a record's extra block: the two vectors a mode-2 point's segment ends on.
struct VecPair { Vec4 a; Vec4 b; };

// Class 0x4D's move slot. A moving object steps its particles (StepListedObjectParticles).
// Otherwise each owned record's live points are copied from the bank in use to the other,
// closing the gaps of the points whose time has come: a still object's point moves by its
// velocity, a curved one's along its Hermite segment (its extra pair moves down with it); the
// w's and the spin follow, the angle advanced for spinning particles. The record then switches banks, or is
// detached when empty. The object's centre and radius are set from the points' bounds, or the
// object is removed when it has none left.
//
// The four pointers named at the top of the loop body and the two named before the third
// vector's copy are what loop.c's giv combination needs (docs/toolchain/loops.md, "Which giv
// absorbs the memory references"): each address of the body is then a pointer plus a
// constant, no `base + 16j` is computed twice, and the third vector's pointers, used more
// than once, take every memory reference of their array; the first two pairs are left as
// registers of their own for the call. The time left is the end's own variable, and the
// record's extra block is read from the record at each use.
void MoveWorldListedObject(WorldListedObject* self, f32 dt)
{
    if (self->mode == LISTED_MODE_MOVING) {
        StepListedObjectParticles(self, dt);
        return;
    }
    Quadratic16 lo = {{3.4028235e+38f}, 3.4028235e+38f, 3.4028235e+38f, 0.0f};
    Quadratic16 hi = {{-3.4028235e+38f}, -3.4028235e+38f, -3.4028235e+38f, 0.0f};
    ViewListWalk walk(&self->members);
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
            Vec4* vel = &from[OWNED_RECORD_VELOCITIES + j];
            Vec4* newPos = &to[kept];
            Vec4* newVel = &to[OWNED_RECORD_VELOCITIES + kept];
            f32 end = vel->w;
            if (end <= g_gameClock.time) {
                removed++;
                continue;
            }
            switch (self->mode) {
            case LISTED_MODE_STILL: {
                Vu0::Vec velocity = Vu0::Vec::Of(*vel);
                *(Vu0::Vec*)newVel = velocity;
                *(Vu0::Vec*)newPos = Vu0::MulAddX(Vu0::Vec::Of(*pos), velocity, Vu0::Vec::Scalar(dt));
                break;
            }
            case LISTED_MODE_CURVED: {
                end -= g_gameClock.time;
                EvaluateHermiteVectorSegment(end, end <? dt, 1.0f, pos, vel, &((VecPair*)node->extraRecord)[j].a, &((VecPair*)node->extraRecord)[j].b, newPos, newVel, 0);
                if (kept != j) {
                    ((VecPair*)node->extraRecord)[kept] = ((VecPair*)node->extraRecord)[j];
                }
                break;
            }
            }
            newPos->w = pos->w;
            newVel->w = vel->w;
            Vec4* spin = &from[OWNED_RECORD_SPINS + j];
            Vec4* newSpin = &to[OWNED_RECORD_SPINS + kept];
            *newSpin = *spin;
            if (self->particleMode == LISTED_PARTICLE_SPINNING) {
                newSpin->w = WrapAngle(spin->w + spin->z * dt);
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
    // No points left: the object ends; otherwise the bounds give its centre and radius.
    if (self->particleCount <= 0) {
        self->desc->removeFromParent(self);
    } else {
        Vec4 center;
        Vu0::Q(center) = Vu0::MulXSum(Vu0::Q(lo), Vu0::Scalar(0.5f), Vu0::Q(hi), Vu0::Scalar(0.5f));
        self->desc02()->setPosition(self, &center);
        self->f2A4 = self->boundRadius = Vu0::Distance(center, *(Vec4*)&hi);
    }
}

struct ScaledBlockSource { u8 pad[0x40]; f32 scale; };

// Slot 37 of the world-listed object: queues the deferred request that draws its particles
// (WriteListedObjectParticlePacket), with the fade the caller gives (1.0 without one).
void SubmitWorldListedObjectBlock(WorldListedObject* owner, void* camera, ScaledBlockSource* src)
{
    DeferredRadiusRequest request;
    FillMemory(&request, 0, sizeof(request));
    request.group = LISTED_PARTICLE_DRAW_GROUP;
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
// An object of a spawner's list as WriteListedObjectParticlePacket draws it: the record whose 0x7C gives the frame.
struct ViewedPartRecord { u8 pad0[0x7C]; PlacedObject* frame; };
struct ViewedPart : PlacedObject { ViewedPartRecord* rec; };
// A matrix the object is drawn at and its fade (0x50 bytes, AllocateBackMemory).
struct ViewedFrame { f32 m[4][4]; f32 fade; u8 pad44[0x50 - 0x44]; };

// The frames of the objects in view (or one identity frame), then one VIF packet per owned record: the
// shared words for the first two, and for each frame its matrix, fade and the record's three
// point arrays. The frame loop's `&frames[i]` is reduced by loop.c's second pass, which this
// file's flags allow (config/cflags.tsv; docs/toolchain/loops.md, "A threshold of 94").
void WriteListedObjectParticlePacket(void* self)
{
    DeferredRadiusRequest* request = (DeferredRadiusRequest*)self;
    ViewedFrame identityFrame;
    ViewedFrame* frames;
    s32 count;
    PushBackMemoryMark();
    WorldListedObject* owner = (WorldListedObject*)request->owner;
    // The frames to draw at: each object of the spawner's list that is in this area, attached, in
    // view and not faded out; or one identity frame.
    if (owner->source != 0 && IsListEmpty((ObjectList*)(((EffectSpawner*)owner->source)->list314)) == 0) {
        count = 0;
        ViewListWalk walk(((EffectSpawner*)owner->source)->list314);
        frames = (ViewedFrame*)AllocateBackMemory(CountListItems((ObjectList*)(((EffectSpawner*)owner->source)->list314)) * sizeof(ViewedFrame));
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
    // One packet per owned record; the first two (one for each half of VU memory) also carry the shared
    // words: the projection, the time, the colours, the curves and the texture registers.
    s32 sent = 0;
    BeginDmaTag(&g_vifPacketWriter);
    ViewListWalk walk(&owner->members);
    OwnedRecord* record;
    while ((record = (OwnedRecord*)walk.Next()) != 0) {
        FlipVifBaseOffset();
        if (sent++ < 2) {
            f32* viewParams;
            s32* drawParams;
            ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, 1, LISTED_VU_VIEW, 0, (u8**)&viewParams);
            Camera* camera = g_camera;
            viewParams[0] = camera->projection.m[0][0];
            viewParams[1] = camera->projection.m[1][1];
            viewParams[2] = owner->f61C;
            viewParams[3] = g_gameClock.time;
            ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, 1, LISTED_VU_DRAW, 0, (u8**)&drawParams);
            drawParams[0] = 0;
            if (owner->pairedColors != 0)
                drawParams[0] |= 1;
            drawParams[1] = owner->colorCount;
            drawParams[2] = owner->regCount;
            *(f32*)&drawParams[3] = g_gameClock.step;
            // The colours end where the GS state packet starts.
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V4_8, owner->colorCount, (u32*)owner->color, LISTED_VU_GS_STATE - owner->colorCount);
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V3_32, 1, (u32*)owner->curve2F0, LISTED_VU_CURVES);
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V3_32, 1, (u32*)owner->curve2E0, LISTED_VU_CURVES + 1);
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V3_32, 1, (u32*)&owner->q300, LISTED_VU_CURVES + 2);
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V3_32, 1, (u32*)owner->curve310, LISTED_VU_CURVES + 3);
            // An additive anim record blends with the second state packet.
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V4_32, 4, (u32*)((void*)((owner->flagRecord->flags & ANIM_RECORD_FLAG_ADDITIVE) != 0 ? g_alphaStatePacket2 : g_alphaStatePacket1)), LISTED_VU_GS_STATE);
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, owner->regCount, owner->regs, LISTED_VU_TEXTURE_REGISTERS, 0);
        }
        // The record's layout in VU memory: where its points start, where the microprogram's
        // output (10 quadwords a point) starts, and the point count.
        Vec4* points = record->points[record->bank];
        u16 layout[3];
        layout[0] = LISTED_VU_POINTS;
        layout[1] = record->count * 10 + LISTED_VU_POINTS;
        layout[2] = record->count;
        CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V3_16, 1, (u32*)layout, LISTED_VU_LAYOUT);
        // For each frame: its matrix and fade, the record's point arrays, and the microprogram of the
        // particle mode.
        for (s32 i = 0; i < count; i++) {
            ViewedFrame* frame = &frames[i];
            Vec4 fade;
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V4_32, 4, (u32*)frame, LISTED_VU_FRAME);
            fade.x = frame->fade;
            CopyWordsToWriter(&g_vifPacketWriter, VIF_UNPACK_V4_32, 1, (u32*)&fade, LISTED_VU_FADE);
            // Each point's three vectors go into a 10-quadword slot.
            WriteVifStcycl(&g_vifPacketWriter, 1, 10);
            if (owner->particleMode == LISTED_PARTICLE_STRETCHED)
                WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, record->count, points + OWNED_RECORD_VELOCITIES, layout[0] + 1, 0);
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, record->count, points + OWNED_RECORD_SPINS, layout[0] + 2, 0);
            WriteVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, record->count, points, layout[0] + 3, 0);
            WriteVifStcycl(&g_vifPacketWriter, 1, 1);
            switch (owner->particleMode) {
            case LISTED_PARTICLE_PLAIN:
                WriteVifMscal(&g_vifPacketWriter, g_listedParticleProgram0);
                break;
            case LISTED_PARTICLE_STRETCHED:
                WriteVifMscal(&g_vifPacketWriter, g_listedParticleProgram1);
                break;
            case LISTED_PARTICLE_SPINNING:
                WriteVifMscal(&g_vifPacketWriter, g_listedParticleProgram2);
                break;
            }
            WriteVifFlush(&g_vifPacketWriter);
        }
    }
    CloseDmaTag(&g_vifPacketWriter);
    PopBackMemoryMark();
}

// When the camera's areas change (a nonzero mask): rebuilds the texture registers of every
// registered listed object whose anim record is drawn in those areas.
void UpdateMatchingListedObjects(s32 mask)
{
    WorldListedObject* object;
    s32 recordMask;
    s32 inArea;
    ListFrame unusedFrame; // never used, but retail's stack frame keeps its room (removed, tried: the frame shrinks)

    if (mask != 0) {
        object = (WorldListedObject*)g_currentWorld->registeredListedObjects.head;

        if (object != 0) {
            do {
                recordMask = object->flagRecord->maskC;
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
