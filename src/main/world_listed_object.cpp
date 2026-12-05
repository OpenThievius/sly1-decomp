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

// The deferred draw request SubmitWorldListedObjectBlock queues for WriteListedObjectParticlePacket.
struct DeferredRadiusRequest { void (*fn)(void* self); s32 zero; s32 count; u8 pad0[0x50 - 0x0C]; f32 radius; u8 pad1[0x60 - 0x54]; void* owner; u8 pad2[0x80 - 0x64]; };

extern u8 g_listedParticleProgram0[];
extern u8 g_listedParticleProgram1[];
extern u8 g_listedParticleProgram2[];

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" s32 WaitDmaChannel(DmaChannel* ch, s32 mode, s32 timeout);
s32 ComputeCameraDistanceFade(Camera* self, u128 d, f32* fade, f32 radius, f32 x);

// The file's .data: the two words InitAlphaStatePackets registers with BuildAlphaStatePacket (4-aligned, so
// the .data starts right after text_panel.cpp's; 0x26131C is padding before class 0x3B's).
s32 g_alphaStatePacket1 = 0;
s32 g_alphaStatePacket2 = 0;

// Builds a small GIF packet that sets the GS TEST_1 register to 0x7180B and ALPHA_1 from the index,
// and hands its buffer over through outPacket.
void BuildAlphaStatePacket(s32 index, void* outPacket)
{
    PacketWriter f;

    InitGifPacket(&f);
    AllocatePacketBuffer(&f, 4);
    BeginGifTag(&f, 0, 1, 0xE);
    AddGifRegisterWrite(&f, 0x47, 0x7180B);
    AddGifRegisterWrite(&f, 0x42, ((u64)(s64)index << 2) | 0x40);
    ReserveGifPackedData(&f, 0x54, 0, 0xA, 0x424242412EULL, 0);
    CloseDmaTag(&f);
    DetachPacketBuffer((PacketWriter*)&f, 0, (u8**)outPacket);
}

// Startup entry: builds the two alpha state packets (indices 1 and 2).
void InitAlphaStatePackets(void)
{
    BuildAlphaStatePacket(1, &g_alphaStatePacket1);
    BuildAlphaStatePacket(2, &g_alphaStatePacket2);
}

// Takes a cleared 0x10C0-byte record from the world's pool for the object (plus a 0x580-byte extra
// record when its mode is 2) and links it into the object's member list; 0 when a pool is empty.
OwnedRecord* AcquireOwnedRecord(WorldListedObject* owner)
{
    OwnedRecord* record = (OwnedRecord*)PopFreeSlot(&owner->world->listedRecordPool);
    if (!record) {
        return 0;
    }
    FillMemory(record, 0, 0x10C0);
    if (owner->mode != 2) {
        record->owner = owner;
    } else {
        void* slot = PopFreeSlot(&owner->world->renderSlotPool);
        record->extraRecord = slot;
        if (slot) {
            FillMemory(slot, 0, 0x580);
            record->owner = owner;
        } else {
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

// Resets the world's first listed object: flag bits, source and particle count cleared, the far
// fade distance set to 1e10, and calls its slot 2.
WorldListedObject* ResetFirstListedObject(World* self)
{
    WorldListedObject* object = (WorldListedObject*)self->unregisteredListedObjects.head;
    if (object != 0) {
        u64 flags = ((object->flags & 0xFFFFFFFFF3FFFFFFull) | 0x08000000ull) & 0xFFFFFFFFCFFFFFFFull | 0x20000000ull;
        object->source = 0;
        object->fadeDistanceFar = 1e10f;
        object->flags = flags;
        object->particleCount = 0;
        object->desc->addToParent(object);
    }
    return object;
}

// Slot 0 of the world-listed object: adds itself to the world's list, sets up its member list and
// flags and a far fade distance of 1e10.
void InitWorldListedObject(WorldListedObject* self)
{
    AppendToList(&self->world->unregisteredListedObjects, self);
    InitPlacedObject(self);
    SetListLinkOffset((ObjectList*)&self->members, 0x1090);
    u64 b = self->flags;
    b &= 0xFFFFFFFFCFFFFFFFull;
    b |= 0x20000000ull;
    b &= 0xFFFFFCFFFFFFFFFFull;
    self->fadeDistanceFar = 1e10f;
    b |= 0x10000000000ull;
    self->flags = b;
}

// Slot 6 of the world-listed object: moves itself from the world's list at +0x1CC0 to the one at
// +0x1CB4 (the one ReleaseWorldListedObject takes it out of) and registers the placed object.
void LeaveWorldLists(WorldListedObject* self)
{
    RemoveFromList(&self->world->unregisteredListedObjects, self);
    AppendToList(&self->world->registeredListedObjects, self);
    RegisterPlacedObject(self);
}

// Slot 7 of the world-listed object: detaches every record it owns, moves itself from the world's
// active list to the deferred release list and unregisters it.
void ReleaseWorldListedObject(WorldListedObject* self)
{
    WorldListedObject* object = self;
    WordListFrame fr;
    sptr e = (sptr)&object->members.head;
    fr.list = e;
    fr.link = e;
    sptr old = *(sptr*)&g_activeListFrames;
    s32 link = *(s32*)(e + 8);
    fr.prev = old;
    fr.offset = link;
    *(sptr*)&g_activeListFrames = (sptr)&fr;
    sptr head = object->members.head;
    fr.link = head + fr.offset;
    sptr node = head;
    while (node != 0) {
        DetachOwnedRecord((OwnedRecord*)node);
        sptr nx = *(sptr*)fr.link;
        fr.link = nx + fr.offset;
        node = nx;
    }
    RemoveFromList(&object->world->registeredListedObjects, self);
    AppendToList(&g_deferredReleaseListA, self);

    UnregisterPlacedObject(self);
    *(sptr*)&g_activeListFrames = fr.prev;
}

// Looks up the animation record x for the object (a default one when none is found), takes its four
// colour bytes halved on the first call, and rebuilds its entries.
void AssignAnimRecord(WorldListedObject* self, s32 x)
{
    AnimRecord* r = FindAnimRecord(x);
    self->flagRecord = r;
    if (r == 0) {
        self->flagRecord = g_animRecords;
    }
    if (self->colorCount == 0) {
        self->colorCount = 1;
        s32 i = 0;
        u8* dst = self->color[0];
        do {
            u8* src = (u8*)self->flagRecord + i;
            dst[i] = (u8)((src[4] + 1) >> 1);
            i++;
        } while (i < 4);
    }
    RebuildAnimRecordEntries(self);
}

// Rebuilds the object's texture register write list from its flag record's texture table: the entry
// count is rounded up to a power of two (below 0x20) and stored in regCount, and each entry becomes
// a write of register 6 with that texture's bits, entries being duplicated up to that count (the
// first few of them, in order).
void RebuildAnimRecordEntries(WorldListedObject* self)
{
    TextureTable* blk = self->flagRecord->elems;
    s32 count = 1;
    s32 duplicates = 0;
    s32 bits = blk->entryCount >> 1;
    s32 entryCount;
    s32 i;
    TextureRegWrite* e;

    // The smallest power of two not below the entry count, kept under 0x20.
    while (bits != 0) {
        bits >>= 1;
        count <<= 1;
    }
    count = count << (count < blk->entryCount);
    while (count >= 0x20) {
        count >>= 1;
    }
    entryCount = blk->entryCount;
    if (entryCount < count) {
        duplicates = count - blk->entryCount;
    }
    self->regCount = count;
    // One register write per entry; the first entries are written twice to fill the count.
    e = self->regs;
    for (i = 0; i < entryCount; i++) {
        e->value = GetTextureRegisterBits(blk, i, 0);
        e->reg = 6;
        if (i < duplicates) {
            e[1] = *e;
            e++;
        }
        e++;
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

// Copies a look source's settings into the listed object: particle mode, colours (halved, in
// reverse order), anim record, the three quadratic curves (over 1/duration) and a rate for the
// register count. The mode is the source's still flag, forced to 1 when its acceleration, drag and
// fC4 are all near zero; mode 0 fills the look direction block.
void ApplyLookSourceToListedObject(WorldListedObject* self, LookSource* src)
{
    LookSourceTail* t = &src->tail;
    self->particleMode = src->tail.particleMode;
    self->f61C = src->tail.f194;
    self->colorCount = src->tail.colorCount;
    // The colours, halved, last first.
    for (s32 i = 0; i < self->colorCount; i++) {
        s32 k = self->colorCount - i - 1;
        for (s32 j = 0; j < 4; j++) {
            self->color[k][j] = ((src->tail.colors + i * 4)[j] + 1) >> 1;
        }
    }
    self->pairedColors = src->tail.pairedColors;
    AssignAnimRecord(self, t->anim);
    // With several texture registers: a rate to step through them (over the span, or over the
    // duration), or the source's fixed values.
    FillMemory(&self->q300, 0, 0x10);
    s32 n = self->regCount;
    if (n >= 2) {
        if (t->rateSpan != 0.0f) {
            self->registerRate = (f32)n / t->rateSpan;
        } else if (t->rateOverDuration != 0) {
            self->registerRate = (f32)n / src->duration;
        } else {
            self->q300 = t->q150;
        }
    }
    RemapQuadraticParameter(&src->curve110, 1.0f / src->duration, 0.0f, (Vec3*)self->curve2F0);
    RemapQuadraticParameter(&src->tail.curve140, 1.0f / src->duration, 0.0f, (Vec3*)self->curve2E0);
    RemapQuadraticParameter(&src->tail.curve160, 1.0f / src->duration, 0.0f, (Vec3*)self->curve310);
    // A source that neither accelerates nor slows draws its particles still (mode 1); a moving one
    // (mode 0) takes the source's motion block.
    s32 st = src->tail.still;
    self->mode = st;
    s32 still = 0;
    if (st == 0) {
        s32 slow = 0;
        if (__builtin_fabsf(Vu0::ToFloatMoved(Vu0::Q(src->acceleration))) < 0.0001f
            && __builtin_fabsf(Vu0::ToFloatY(Vu0::Q(src->acceleration))) < 0.0001f
            && __builtin_fabsf(Vu0::ToFloatZ(Vu0::Q(src->acceleration))) < 0.0001f) {
            slow = 1;
        }
        if (slow && src->drag == 0.0f && src->fC4 == 0.0f) {
            still = 1;
        }
    }
    if (still) {
        self->mode = 1;
    }
    FillMemory(self->spin, 0, 0x50);
    if (self->mode == 0) {
        FillLookDirectionBlock(self->spin, src);
    }
}

// Slot 17 of the world-listed object: base update, then calls its own slot 3 unless its record's
// mask matches the camera's.
void UpdateWorldListedObject(WorldListedObject* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    ClearRootTries(self);
    AnimRecord* sub = self->flagRecord;
    Camera* g = g_camera;
    s32 hit = 0;
    u32 flags = sub->maskC;
    u32 mask = g->areaMask;

    if ((flags & 0x10000000) != 0 || (mask & flags) == mask)
        hit = 1;
    if (hit == 0)
        self->desc->removeFromParent(self);
}

// Slot 23 of the world-listed object: copies as a listener of src and, when src is an effect
// spawner (kind 0x50), takes it as its source with its fade distance.
void CopyWorldListedObject(WorldListedObject* self, BaseObject* src)
{
    AddObjectListener(self, src);
    if (IsObjectOfKind(src, 0x50) != 0) {
        EffectSpawner* from = (EffectSpawner*)src;
        self->source = from;
        self->fadeDistanceFar = from->fadeDistanceFar;
        if (IsListEmpty((ObjectList*)from->list314) == 0) {
            self->flags &= 0xFFFFFFFFF3FFFFFFULL;
            self->flags &= 0xFFFFFFFFCFFFFFFFULL;
        }
    }
}

// Runs the microprogram at 0x10 over count particles (Vu0::ParticleFilter): a particle whose
// extra.w has passed is dropped, the others are packed down in all three arrays with the
// microprogram's results, and the two bounds come back updated. Returns how many were dropped.
s32 FilterParticleVerticesVu0(const f32* m, u128 scaleBits, Vec4* pos, Vec4* extra, Vec4* items, s32 count, s32 mode,
                              void* boundA, void* boundB)
{
    s32 j = -1;
    s32 dropped = 0;
    f32 now = g_gameTime;
    Vu0::ParticleFilter::Start(*(u128*)m, *(u128*)(m + 4), *(u128*)(m + 8), *(u128*)(m + 12), scaleBits, *(u128*)boundA,
                               *(u128*)boundB, *(u128*)extra, *(u128*)pos);
    for (s32 i = 0; i < count; i++) {
        if (extra[i].w <= now) {
            dropped++;
            Vu0::ParticleFilter::Wait();
        } else {
            j++;
            items[j] = items[i];
            if (mode == 2) {
                items[j].w = WrapAngle(items[i].w + items[i].z * Vu0::ToFloatMoved(scaleBits));
            }
            Vu0::ParticleFilter::Wait();
            Vu0::ParticleFilter::Results(*(u128*)&extra[j], *(u128*)&pos[j]);
        }
        Vu0::ParticleFilter::Next(*(u128*)&extra[i + 1], *(u128*)&pos[i + 1]);
    }
    Vu0::ParticleFilter::Bounds(*(u128*)boundA, *(u128*)boundB);
    return dropped;
}

// The object's filter mode (particleMode), read into the caller's variable.
static inline void GetParticleMode(const WorldListedObject* self, s32* mode)
{
    *mode = self->particleMode;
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
    Vec4 mat[4];
    WordListFrame fr;
    // Walk the owned records with a registered list walk; the first one's arrays go to the
    // scratchpad ahead of the loop.
    sptr e = (sptr)&self->members.head;
    fr.list = e;
    fr.link = e;
    sptr old = *(sptr*)&g_activeListFrames;
    s32 link = *(s32*)(e + 8);
    fr.prev = old;
    fr.offset = link;
    *(sptr*)&g_activeListFrames = (sptr)&fr;
    TurnMatrixBySpin((EffectSpinRecord*)self->spin, dt, (f32*)mat);
    sptr head = *(sptr*)fr.link;
    fr.link = head + fr.offset;
    OwnedRecord* node = (OwnedRecord*)head;
    Vec4* p = node->points[node->bank];
    StartToSprChain(node->count * 16, p, node->count * 16, p + 0x2C, node->count * 16, p + 0x58, 0, 0);
    while (node != 0) {
        // Wait for this record's transfer, and start the next record's into the other half.
        DmaChannel* ch = g_toSprChannel;
        WaitDmaChannel(ch, 0, 0);
        g_sprTransferIndex = 1 - g_sprTransferIndex;
        SprTransfer* t = &g_sprTransfers[g_sprTransferIndex];
        t->state = 2;
        OwnedRecord* next = *(OwnedRecord**)fr.link;
        fr.link = (sptr)next + fr.offset;
        if (next != 0) {
            p = next->points[next->bank];
            StartToSprChain(next->count * 16, p, next->count * 16, p + 0x2C, next->count * 16, p + 0x58, 0, 0);
        }
        // Filter this record's particles, and send the survivors back into its other bank.
        u128 dtScalar = Vu0::ScalarInGpr(dt);
        s32 mode;
        GetParticleMode(self, &mode);
        s32 used = FilterParticleVerticesVu0((const f32*)mat, dtScalar, (Vec4*)SprBlock::Of(0), (Vec4*)SprBlock::Of(1), (Vec4*)SprBlock::Of(2),
                                             node->count, mode, &lo, &hi);
        s32 nb = (node->bank + 1) & 1;
        p = node->points[nb];
        StartFromSprChain(p, p + 0x2C, p + 0x58, 0);
        node->count -= used;
        self->particleCount -= used;
        if (node->count <= 0) {
            DetachOwnedRecord(node);
        } else {
            node->bank = nb;
        }
        node = next;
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
    *(sptr*)&g_activeListFrames = fr.prev;
}

// One entry of a record's extra block: the two vectors a mode-2 point's segment ends on.
struct VecPair { Vec4 a; Vec4 b; };

// Class 0x4D's move slot. Mode 0 steps the particles (StepListedObjectParticles). Otherwise
// each member record's live points are copied from the bank in use to the other, closing the
// gaps of the points whose time has come: a mode-1 point moves by its velocity, a mode-2 point
// along its Hermite segment (its extra pair moves down with it); the w's and the third
// vector follow, the angle advanced when particleMode is 2. The record then switches banks, or is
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
    if (self->mode == 0) {
        StepListedObjectParticles(self, dt);
        return;
    }
    Quadratic16 lo = {{3.4028235e+38f}, 3.4028235e+38f, 3.4028235e+38f, 0.0f};
    Quadratic16 hi = {{-3.4028235e+38f}, -3.4028235e+38f, -3.4028235e+38f, 0.0f};
    WordListFrame fr;
    sptr e = (sptr)&self->members.head;
    fr.list = e;
    fr.link = e;
    sptr old = *(sptr*)&g_activeListFrames;
    s32 link = *(s32*)(e + 8);
    fr.prev = old;
    fr.offset = link;
    *(sptr*)&g_activeListFrames = (sptr)&fr;
    sptr head = *(sptr*)fr.link;
    fr.link = head + fr.offset;
    OwnedRecord* node = (OwnedRecord*)head;
    while (node != 0) {
        Vec4* cur = node->points[node->bank];
        s32 out = 0;
        s32 removed = 0;
        s32 nb = (node->bank + 1) & 1;
        Vec4* nxt = node->points[nb];
        // Copy each live point to the other bank, moved for the step; a point whose time is up is
        // dropped.
        for (s32 j = 0; j < node->count; j++) {
            Vec4* pos = &cur[j];
            Vec4* vel = &cur[0x2C + j];
            Vec4* npos = &nxt[out];
            Vec4* nvel = &nxt[0x2C + out];
            f32 end = vel->w;
            if (end <= g_gameClock.time) {
                removed++;
                continue;
            }
            switch (self->mode) {
            case 1: {
                Vu0::Vec v = Vu0::Vec::Of(*vel);
                *(Vu0::Vec*)nvel = v;
                *(Vu0::Vec*)npos = Vu0::MulAddX(Vu0::Vec::Of(*pos), v, Vu0::Vec::Scalar(dt));
                break;
            }
            case 2: {
                end -= g_gameClock.time;
                EvaluateHermiteVectorSegment(end, end <? dt, 1.0f, pos, vel, &((VecPair*)node->extraRecord)[j].a, &((VecPair*)node->extraRecord)[j].b, npos, nvel, 0);
                if (out != j) {
                    ((VecPair*)node->extraRecord)[out] = ((VecPair*)node->extraRecord)[j];
                }
                break;
            }
            }
            npos->w = pos->w;
            nvel->w = vel->w;
            Vec4* rec = &cur[0x58 + j];
            Vec4* nrec = &nxt[0x58 + out];
            *nrec = *rec;
            if (self->particleMode == 2) {
                nrec->w = WrapAngle(rec->w + rec->z * dt);
            }
            Vu0::Q(lo) = Vu0::Min(Vu0::Q(lo), Vu0::Q(*npos));
            Vu0::Q(hi) = Vu0::Max(Vu0::Q(hi), Vu0::Q(*npos));
            out++;
        }
        node->count -= removed;
        self->particleCount -= removed;
        if (node->count <= 0) {
            DetachOwnedRecord(node);
        } else {
            node->bank = nb;
        }
        sptr next = *(sptr*)fr.link;
        fr.link = next + fr.offset;
        node = (OwnedRecord*)next;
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
    *(sptr*)&g_activeListFrames = fr.prev;
}

struct ScaledBlockSource { u8 pad[0x40]; f32 scale; };

// Slot 37 of the world-listed object: queues a deferred draw request (the particle packet writer,
// radius from the source or 1.0) for it.
void SubmitWorldListedObjectBlock(WorldListedObject* owner, void* camera, ScaledBlockSource* src)
{
    DeferredRadiusRequest blk;
    FillMemory(&blk, 0, (u32)0x80);
    blk.count = 0xF;
    blk.fn = WriteListedObjectParticlePacket;
    blk.zero = 0;
    if (src != 0) {
        blk.radius = src->scale;
    } else {
        blk.radius = 1.0f;
    }
    blk.owner = owner;
    QueueDeferredRequest((DeferredRequest*)&blk);
}

// A matrix copied as four quadwords.
struct Mat4x4Copy { u128 r[4]; };
// An object of a spawner's list as WriteListedObjectParticlePacket draws it: the record whose 0x7C gives the frame.
struct ViewedPartRecord { u8 pad0[0x7C]; PlacedObject* frame; };
struct ViewedPart : PlacedObject { ViewedPartRecord* rec; };
// A mesh of a listed object's own list: two banks of vertex data, the bank in use and the count.
struct ListedMesh { u8 bank[2][0x840]; s32 current; s32 count; };
// A matrix the object is drawn at and its fade (0x50 bytes, AllocateBackMemory).
struct ViewedFrame { f32 m[4][4]; f32 fade; u8 pad44[0x50 - 0x44]; };

// A walk of a list on g_activeListFrames, popped when it ends.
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

// The frames of the objects in view (or one identity frame), then one VIF packet per mesh: the
// shared words for the first two, and for each frame its matrix, fade and the mesh's three
// vertex banks. The frame loop's `&frames[i]` is reduced by loop.c's second pass, which this
// file's flags allow (config/cflags.tsv; docs/toolchain/loops.md, "A threshold of 94").
void WriteListedObjectParticlePacket(void* self)
{
    DeferredRadiusRequest* req = (DeferredRadiusRequest*)self;
    ViewedFrame one;
    ViewedFrame* frames;
    s32 count;
    PushBackMemoryMark();
    WorldListedObject* owner = (WorldListedObject*)req->owner;
    // The frames to draw at: each object of the spawner's list that is in this area, attached, in
    // view and not faded out; or one identity frame.
    if (owner->source != 0 && IsListEmpty((ObjectList*)(((EffectSpawner*)owner->source)->list314)) == 0) {
        count = 0;
        ViewListWalk walk(((EffectSpawner*)owner->source)->list314);
        frames = (ViewedFrame*)AllocateBackMemory(CountListItems((ObjectList*)(((EffectSpawner*)owner->source)->list314)) * sizeof(ViewedFrame));
        ViewedFrame* cur = frames;
        ViewedPart* e;
        while ((e = (ViewedPart*)walk.Next()) != 0) {
            if ((e->visibilityMask & g_camera->areaMask) == g_camera->areaMask && IsObjectAttached(e)) {
                Vec4 pos;
                Mat3 rot;
                if (e->rec->frame != 0) {
                    pos = e->rec->frame->worldPos;
                    rot = e->rec->frame->worldRot;
                } else {
                    pos = e->worldPos;
                    if (e->parent != 0)
                        rot = ((PlacedObject*)e->parent)->worldRot;
                    else
                        rot = g_identityMatrix;
                }
                f32 radius = owner->boundRadius;
                Camera* cam = g_camera;
                u128 d = Vu0::Sub(Vu0::Add(Vu0::Rotate(rot, Vu0::Vec::Of(owner->pos)), Vu0::Vec::Of(pos)), Vu0::Vec::Of(cam->position)).q;
                u128 ones = Vu0::Ones();
                if ((Vu0::PlaneSigns(Vu0::Q(cam->planes[0]), Vu0::Q(cam->planes[1]), Vu0::Q(cam->planes[2]), d, ones, Vu0::Scalar(radius)) ^ 0xF0) == 0) {
                    if (ComputeCameraDistanceFade(cam, d, &cur->fade, radius, e->fadeDistanceFar) != 0) {
                        BuildMatrixFromRotationAndTranslation(&pos, &rot, (Mat4A*)cur);
                        cur++;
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
        frames = &one;
        count = 1;
        *(Mat4x4Copy*)one.m = *(const Mat4x4Copy*)&g_identityMatrix4.m;
        one.fade = req->radius;
    }
    // One packet per mesh; the first two (one for each half of VU memory) also carry the shared
    // words: the projection, the time, the colours, the curves and the texture registers.
    s32 sent = 0;
    BeginDmaTag(&g_vifPacketWriter);
    ViewListWalk walk(&owner->members);
    ListedMesh* mesh;
    while ((mesh = (ListedMesh*)walk.Next()) != 0) {
        FlipVifBaseOffset();
        if (sent++ < 2) {
            f32* viewParams;
            s32* drawParams;
            ReserveVifUnpack(&g_vifPacketWriter, 0xC, 1, 5, 0, (u8**)&viewParams);
            Camera* cam = g_camera;
            viewParams[0] = cam->projection.m[0][0];
            viewParams[1] = cam->projection.m[1][1];
            viewParams[2] = owner->f61C;
            viewParams[3] = g_gameClock.time;
            ReserveVifUnpack(&g_vifPacketWriter, 0xC, 1, 6, 0, (u8**)&drawParams);
            drawParams[0] = 0;
            if (owner->pairedColors != 0)
                drawParams[0] |= 1;
            drawParams[1] = owner->colorCount;
            drawParams[2] = owner->regCount;
            *(f32*)&drawParams[3] = g_gameClock.step;
            CopyWordsToWriter(&g_vifPacketWriter, 0xE, owner->colorCount, (u32*)owner->color, 0x30 - owner->colorCount);
            CopyWordsToWriter(&g_vifPacketWriter, 8, 1, (u32*)owner->curve2F0, 1);
            CopyWordsToWriter(&g_vifPacketWriter, 8, 1, (u32*)owner->curve2E0, 2);
            CopyWordsToWriter(&g_vifPacketWriter, 8, 1, (u32*)&owner->q300, 3);
            CopyWordsToWriter(&g_vifPacketWriter, 8, 1, (u32*)owner->curve310, 4);
            CopyWordsToWriter(&g_vifPacketWriter, 0xC, 4, (u32*)((void*)((owner->flagRecord->flags & 1) != 0 ? g_alphaStatePacket2 : g_alphaStatePacket1)), 0x30);
            WriteVifUnpack(&g_vifPacketWriter, 0xC, owner->regCount, owner->regs, 0xF, 0);
        }
        u8* bank = mesh->bank[mesh->current];
        u16 hdr[3];
        hdr[0] = 0x34;
        hdr[1] = mesh->count * 10 + 0x34;
        hdr[2] = mesh->count;
        CopyWordsToWriter(&g_vifPacketWriter, 9, 1, (u32*)hdr, 0);
        // For each frame: its matrix and fade, the mesh's vertex banks, and the microprogram of the
        // particle mode.
        for (s32 i = 0; i < count; i++) {
            ViewedFrame* f = &frames[i];
            Vec4 fade;
            CopyWordsToWriter(&g_vifPacketWriter, 0xC, 4, (u32*)f, 7);
            fade.x = f->fade;
            CopyWordsToWriter(&g_vifPacketWriter, 0xC, 1, (u32*)&fade, 0xB);
            WriteVifStcycl(&g_vifPacketWriter, 1, 10);
            if (owner->particleMode == 1)
                WriteVifUnpack(&g_vifPacketWriter, 0xC, mesh->count, bank + 0x2C0, hdr[0] + 1, 0);
            WriteVifUnpack(&g_vifPacketWriter, 0xC, mesh->count, bank + 0x580, hdr[0] + 2, 0);
            WriteVifUnpack(&g_vifPacketWriter, 0xC, mesh->count, bank, hdr[0] + 3, 0);
            WriteVifStcycl(&g_vifPacketWriter, 1, 1);
            switch (owner->particleMode) {
            case 0:
                WriteVifMscal(&g_vifPacketWriter, g_listedParticleProgram0);
                break;
            case 1:
                WriteVifMscal(&g_vifPacketWriter, g_listedParticleProgram1);
                break;
            case 2:
                WriteVifMscal(&g_vifPacketWriter, g_listedParticleProgram2);
                break;
            }
            WriteVifFlush(&g_vifPacketWriter);
        }
    }
    CloseDmaTag(&g_vifPacketWriter);
    PopBackMemoryMark();
}

// For a nonzero mask, rebuilds the animation record entries of every listed object whose record's
// mask has bit 0x10000000 or contains all of the mask's bits.
void UpdateMatchingListedObjects(s32 mask)
{
    WorldListedObject* node;
    s32 v;
    s32 go;
    ListFrame frame;

    if (mask != 0) {
        node = (WorldListedObject*)g_currentWorld->registeredListedObjects.head;

        if (node != 0) {
            do {
                v = node->flagRecord->maskC;
                go = 0;
                if ((v & 0x10000000) != 0 || (mask & v) == mask) {
                    go = 1;
                }
                if (go) {
                    RebuildAnimRecordEntries(node);
                }
                node = node->next;
            } while (node != 0);
        }
    }
}
