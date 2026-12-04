// SPDX-License-Identifier: CC0-1.0
// The file from 0x146100 to 0x149398 (its .rodata from 0x249E50, its .data from 0x2619A0):
// class 0x39's methods (0x146100 to 0x146340), then class 0x55 and the classes 0x56 to 0x5B
// derived from it, with their helpers: the pickups (include/pickup.h). Its name is ours, after
// them.
#include "common.h"
#include "asm_functions.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "asm_func.h"
#include "pickup.h"
#include "object_event.h"
#include "world.h"
#include "scaled_offset_object.h"
#include "game_progress.h"
#include "object_link.h"
#include "switched_collider.h"
#include "camera.h"
#include "effect.h"
#include "screen_element.h"
#include "font.h"
#include "flag_table.h"
#include "deferred_request.h"
#include "shapes.h"
#include "list_iter.h"
#include "object_finder.h"
#include "functions/base_object.h"
#include "functions/buffered_stream.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/commentary_best_time.h"
#include "functions/effect.h"
#include "functions/flagged_object.h"
#include "functions/game_progress.h"
#include "functions/matrix.h"
#include "functions/memory_card.h"
#include "functions/placed_object.h"
#include "functions/pooled_object.h"
#include "functions/state_walker.h"
#include "functions/warp_menu.h"
#include "functions/world_contacts.h"
struct PlacedObject;

struct Mat3;
struct Vec4;


// Types other files define, named by the parameters of their functions declared here.
struct MemoryCard;
struct ScaledTransform;

extern u8 g_flagTable[];

extern s32 g_displayMode;
extern f32 g_frameDt;
struct BufferedStream;
struct Collider;
void ApplyScaledOffset(ScaledOffsetObject* self);
void AppendQueuedCall(World* self, void* code, void* arg, s32 c, s32 d);
void FinishCoinVanish(CoinPickup* self);

// What a pickup tells the world's object (World::endListener, its slot 27) or its listener (slot
// 31): its state and itself.
struct StateMessage {
    s32 state;              // 0x00
    void* sender;           // 0x04
};

// The frame of a pickup's message handler (func_00147EF8, func_00148770, func_00148E40): the
// message it sends, and the code func_001B6598 gives it at 0x50.
struct NotifyFrame {
    StateMessage note;      // 0x00
    u8 pad08[0x50 - 0x08];
    s32 code;               // 0x50
    u8 pad54[0x60 - 0x54];
};

// The 0x50-byte message a pickup sends its listener's slot 31 (func_00148298, func_00148888,
// func_00148FF0): the new state and the sender.
struct ListenerMessage {
    s32 state;              // 0x00
    void* sender;           // 0x04
    u8 pad08[0x40 - 0x08];
    s32 units;              // 0x40: the whole units counted so far (state 7)
    u8 pad44[0x50 - 0x44];
};

extern u8 g_flagTable[];

// g_coinCountCaption's rate (CounterCaption::rate) as a byte-packed field: CollectCoin's first
// store to it is unaligned in retail.
struct __attribute__((packed)) CaptionBoxView {
    u8 pad0[0x26C];
    f32 rate;
};

void AwardLuckyCharm(World* world);
void AddLife(void);


extern s32 g_timerCaptionState;
SwitchedCollider* GetActiveSwitchedCollider(void);


extern s32 g_memoryChecksumFailed;
extern u8 g_assistController[];
extern u8 g_memoryCard[];
struct AssistController;
extern void* g_sprintHourglass;
void AppendQueuedCall(World* self, void* code, void* arg, s32 c, s32 d);

extern f32 g_gameTime;
struct PlayingSound;
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* p2, Vec4* p3,
                   f32 fa, f32 fb, f32 fc, f32 fd, f32 fe, f32* p4, U64P* p5);

void AppendQueuedCall(World* self, void* code, void* arg, s32 c, s32 d);
void FinishExtraLifeVanish(ExtraLifePickup* self);

extern s32 g_displayMode;
extern f32 g_frameDt;

extern void* g_extraLifeCollectEffectParams[28];
extern u8 g_flagTable[];
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* p2, Vec4* p3,
                   f32 fa, f32 fb, f32 fc, f32 fd, f32 fe, f32* p4, U64P* p5);
void CollectExtraLife(ExtraLifePickup* pickup);

void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* p2, Vec4* p3,
                   f32 fa, f32 fb, f32 fc, f32 fd, f32 fe, f32* p4, U64P* p5);
extern u8 g_timerCaptionActive[];

extern u8 g_camera[];
extern u8 g_identityMatrix[];

extern u8 g_identityMatrix[];
extern u8 g_zeroVector[];
extern f32 g_scatterStagger;
void PushBackMemoryMark(void);
Pickup** AllocateBackMemory(s32 size);
s32 GatherFreePickups(World* self, s32 kind, s32 max, Pickup** out);
struct ValueListObject;
void PopBackMemoryMark(void);


struct __attribute__((aligned(16))) PickupQuad {
    s32 a, b, c, d;
};

struct Ctx_148038;
extern f32 g_awardedCharmScreenPoint[4];
extern u8 g_identityMatrix[];
extern u8 g_zeroVector[];
extern PickupQuad g_awardedCharmVelocity;
s32 GatherFreePickups(World* self, s32 kind, s32 max, Pickup** out);

extern void* g_coinCollectEffectParams[28];
void CollectCoin(CoinPickup* coin);
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* p2, Vec4* p3,
                   f32 fa, f32 fb, f32 fc, f32 fd, f32 fe, f32* p4, U64P* p5);

ObjectLink g_pickupLinks[5] = {

    { 0, 0x25F, 0x2E4 },
    { 2, 0x25B, 0x324 },
    { 2, 0x25C, 0x328 },
    { 2, 0x25E, 0x380 },
    { 2, 0x25D, 0x384 },
};
f32 g_pickupDragRate = -5.0f;
f32 g_pickupAimZScale = 0.25f;
f32 g_pickupGrowTime = 1.0f;
f32 g_pickupArriveTime = 0.25f;
f32 g_pickupFallTimeout = 5.0f;
f32 g_pickupFallAcceleration[4] = { 0.0f, 0.0f, -2250.0f, 0.0f };
f32 g_pickupOrbitTarget[4] = { 0.0f, 75.0f, 85.0f, 0.0f };
f32 g_pickupRollRamp[4] = { 10.0f, 0.0f, 0.25f, 0.0f };
f32 g_pickupOrbitRamps[12] = { 20.0f, 5.0f, 0.150000006f, 120.0f, 800.0f, 50.0f, 0.25f, 4500.0f, 800.0f, 50.0f, 0.25f, 4500.0f };
f32 g_pickupTouchRadius = 300.0f;
f32 g_pickupGlintInterval = 1.0f;
// The direction UpdatePickup converts out of the object's frame (TransformDirectionBetweenFrames
// takes a Vec4): aligned to 16, which leaves the 8 bytes of zeros retail has after D_00261A54.
Vec4 g_pickupFacingDirection = { 1.0f, 1.0f, 0.0f, 0.0f };
f32 g_charmPushOffOffset[4] = { -250.0f, 0.0f, 600.0f, 0.0f };
f32 g_pickupGrowScaleCurve[4] = { 1.0f, -0.300000012f, 0.0f, 0.0f };
f32 g_pickupArriveScaleCurve[4] = { 0.699999988f, -0.400000006f, 0.0f, 0.0f };
f32 g_awardedCharmStartVelocity[4] = { 0.0f, 800.0f, 1200.0f, 0.0f };
f32 g_awardedCharmScreenPoint[4] = { -0.6f, 0.85f, 300.0f, 0.0f };
PickupQuad g_awardedCharmVelocity = { 0x40A00000, (s32)0xC3FA0000, 0, 0 };
void* g_coinCollectEffectParams[28] = {
    (void*)0xBF59999A, (void*)0x3F4CCCCD, (void*)0x42C80000, 0,
    (void*)0xBF800000, (void*)0xBF800000, 0, 0,
    (void*)0xBF800000, (void*)0x40000000, 0, 0,
    (void*)0x3F800000, (void*)0x40400000, 0, 0,
    0, 0, (void*)0x3F800000, 0,
    (void*)0x3F800000, (void*)0xBF4CCCCD, 0, 0,
    (void*)CollectCoin, 0, 0, 0
};
f32 g_scatterStagger = 0.05f;
f32 g_scatterSpeedRange[2] = { 75.0f, 1e+02f };
f32 g_scatterLiftRange[4] = { 1e+03f, 1.3e+03f, 0.0f, 0.0f };
void* g_extraLifeCollectEffectParams[28] = {
    (void*)0xBD4CCCCD, (void*)0x3F4CCCCD, (void*)0x42C80000, 0,
    (void*)0xBF800000, (void*)0xBF800000, 0, 0,
    (void*)0xBF800000, (void*)0x40000000, 0, 0,
    (void*)0x3F800000, (void*)0x40400000, 0, 0,
    0, 0, (void*)0x3F800000, 0,
    (void*)0x3F800000, (void*)0xBF4CCCCD, 0, 0,
    (void*)(void (*)(void))CollectExtraLife, 0, 0, 0
};
f32 g_nitroProbeOffset[4] = { 0.0f, 0.0f, 200.0f, 0.0f };
f32 g_nitroPushScale = 0.75f;
f32 D_00261BE4 = -1.0f;

// Initialises the collider with a scale of 100.
void InitScaledOffsetObject(ScaledOffsetObject* self)
{
    InitCollider(self);
    self->scale = 100.0f;
}

// Loads the collider, then the two offset factors.
void LoadScaledOffsetObject(ScaledOffsetObject* self, void* p)
{
    LoadCollider(self, (BufferedStream*)p);
    self->factorX = ReadBufferedFloat((BufferedStream*)p);
    self->factorY = ReadBufferedFloat((BufferedStream*)p);
}

// Starts the placed object and applies the offset.
void StartScaledOffsetObject(ScaledOffsetObject* self)
{
    StartPlacedObject(self);
    ApplyScaledOffset(self);
}

// Pushes one end of a contact out along the cross product of the object's second axis and the
// contact normal by the scale, normalised; does nothing when that vector is almost zero.
void ResolveScaledOffsetContact(ScaledOffsetObject* self, BodyContact* c, s32 end)
{
    Vec4 push;
    Vu0::Q(push) = Vu0::Cross(Vu0::Q(self->m110.r[1]), Vu0::Q(c->normal));
    f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(push)));
    if (!(len < 0.0001f)) {
        Vec4 w;
        Vec4* v = &c->end[end].v30;
        u128 cur = Vu0::Q(*v);
        Vu0::Q(w) = Vu0::FromFloat(-(self->scale / len));
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(push), Vu0::Q(w));
        Vu0::Q(*v) = Vu0::Sub(cur, Vu0::Q(push));
    }
}

// Sets the scale and, when it changed, clears the root's state bits, reapplies the offset and
// clears the root tries.
void SetOffsetScale(ScaledOffsetObject* self, f32 v)
{
    if (v != self->scale) {
        self->scale = v;
        ClearRootObjectStateBits(self->world, self, 7);
        ApplyScaledOffset(self);
        ClearRootTries(self);
    }
}

// Finds the first element of kind 6 and sets its x and y offset to the scale times the object's two
// factors, negated.
void ApplyScaledOffset(ScaledOffsetObject* self)
{
    for (s32 i = 0; i < self->elemCount; i++) {
        if (self->elems[i]->kind == 6) {
            PlacedObjectElement* e = self->elems[i];
            e->x = -(self->scale * self->factorX);
            e->y = -(self->scale * self->factorY);
            break;
        }
    }
}

// Initialises the placed object, adds the pickup to the world's pickup list (0x1C54), takes a flag
// table index for it and sets the defaults: initially at rest, count rate 30, tint 0x10,
// collectible.
void InitPickup(Pickup* self)
{
    self->initialState = PICKUP_STATE_IDLE;
    self->countRate = 30.0f;
    self->state = self->idleEvent = -1;
    InitPlacedObject(self);
    AppendToList(&self->world->pickupList, self);
    s32 v = TakeFlagTableIndex((FlagTable*)g_flagTable);
    self->collectedFlagIndex = v;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE] = OBJECT_EVENT_FLAG_STRIKE;
    self->collectible = 1;
}

// Marks the object, loads the placed object and resolves its links.
void LoadPickup(Pickup* self, void* arg)
{
    SetAimSpotEnabled(self, 1);
    LoadPlacedObject(self, arg);
    ResolveObjectLinks(self, 5, g_pickupLinks);
}

// Copies the placed object but keeps this pickup's own list link and collected flag index.
void CopyPickup(Pickup* self, void* arg)
{
    s32 keep = self->collectedFlagIndex;
    u64 tmp;
    __builtin_memcpy(&tmp, self->tail374, 8);
    CopyPlacedObject(self, (PlacedObject*)arg);
    __builtin_memcpy(self->tail374, &tmp, 8);
    self->collectedFlagIndex = keep;
}

// Starts the placed object, finds and starts its class 0x75 object, and puts the pickup in its
// initial state, or gone when its flag-table bit says it was already collected (except in A
// Deadly Dance, level 0x308).
void StartPickup(Pickup* self)
{
    StartPlacedObject(self);
    void* r = FindFirstObjectByIdGathered(self->world, 1, 0x75, self);
    self->joinedObject = (BaseObject*)r;
    if (r != 0) {
        ((void (*)(void*))((void**)*(void***)r)[7])(r);
    }
    GameProgress* g = g_saveData;
    if (((g->episodeIndex << 8) | g->levelIndex) != 0x308) {
        if (TestFlagTableBit((FlagTable*)g_flagTable, self->collectedFlagIndex)) {
            self->initialState = PICKUP_STATE_GONE;
        }
    }
    self->desc02()->m2F(self, self->initialState);
}

extern f32 g_gameTime;
extern u8 g_camera[];
extern u8 g_zeroVector[];
extern f32 g_pickupDragRate;
extern f32 g_pickupAimZScale;
extern f32 g_pickupArriveTime;
extern f32 g_pickupOrbitTarget[4];
extern f32 g_pickupRollRamp[4];
extern f32 g_pickupOrbitRamps[12];
extern u8 g_unitXVector[];
extern const Vec4 g_unitZVector;
void* GetActiveSwitchedColliderData(void);
extern Player* g_player;
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// What the active switched collider (the player) gives a pickup (GetActiveSwitchedColliderData): the
// object it is placed by, the one it times its frame on and the one whose heading it takes.
struct PickupLead {
    s32 f00;
    PlacedObject* placementObject;
    u8 pad08[0x0C - 0x08];
    PlacedObject* timingObject;
    u8 pad10[0x18 - 0x10];
    PlacedObject* headingObject;
};

// The sources an object's animation gives (slot 0 of each): an offset or a frame, and a spin.
struct PickupSource;
struct PickupSourceVt { void (*get)(PickupSource* self, Pickup* owner, s32 z, void* a, Vec4* b, f32 t, f32 u); };
struct PickupSource { PickupSourceVt* vt; };
struct PickupSources { u8 pad0[4]; PickupSource* pos; PickupSource* rot; };
struct PickupAnimDesc { u8 pad0[0x9C]; PickupSources* sources; };
struct PickupAnim { u8 pad0[8]; PickupAnimDesc* desc; u8 pad0C[0x14 - 0x0C]; f32 f14; f32 f18; };
struct PickupHost { u8 pad0[0x24]; PickupAnim* anim; };

static inline s32 IsNearlyEqual(f32 a, f32 b)
{
    return AreFloatsNearlyEqual(a, b, 0.0001f);
}

// A walk of a list with its frame pushed on g_activeListFrames for as long as it lives.
struct PickupListFrame {
    void* list;
    void* cursor;
    s32 next_off;
    PickupListFrame* prev;
    PickupListFrame(ObjectList* l)
    {
        list = l;
        cursor = l;
        next_off = l->offset;
        prev = (PickupListFrame*)g_activeListFrames;
        g_activeListFrames = (ListFrame*)this;
    }
    ~PickupListFrame() { g_activeListFrames = (ListFrame*)prev; }
};

// An object's placement set to the product a b of two rotations (MulRotation's rows): the
// object's own pointer is the one the rows are stored through.
static inline void SetRotationProduct(PlacedObject* o, const Mat3& a, const Mat3& b)
{
    Mat3 r;
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Vu0::Q(x) = Vu0::RotateUntied(a, Vu0::Q(b.r[0]));
    r.r[0] = x;
    Vu0::Q(y) = Vu0::RotateUntied(a, Vu0::Q(b.r[1]));
    r.r[1] = y;
    Vu0::Q(z) = Vu0::RotateUntied(a, Vu0::Q(b.r[2]));
    r.r[2] = z;
    o->rot = r;
}

// The same with a's rows loaded once as values and each row's two stores chained, as
// MulRotationRowsX (include/mul_rotation.h).
static inline void SetRotationProductRows(PlacedObject* o, const Mat3& a, const Mat3& b)
{
    const u128* q = (const u128*)&a;
    u128 a0 = q[0];
    u128 a1 = q[1];
    u128 a2 = q[2];
    const u128* p = (const u128*)&b;
    u128 b0 = p[0];
    u128 b1 = p[1];
    u128 b2 = p[2];
    Vec4 x;
    Vec4 y;
    Vec4 z;
    Mat3 r;
    Vu0::Q(x) = Vu0::Q(r.r[0]) = Vu0::RotateRows(a0, a1, a2, b0);
    Vu0::Q(y) = Vu0::Q(r.r[1]) = Vu0::RotateRows(a0, a1, a2, b1);
    Vu0::Q(z) = Vu0::Q(r.r[2]) = Vu0::RotateRows(a0, a1, a2, b2);
    o->rot = r;
}

// Moves the pickup for its state each frame (dt in seconds; quiet suppresses the sounds). An
// awarded lucky charm orbits the player (PICKUP_STATE_ORBITING), steering its angle toward the
// heading of the object it leads, then flies into him (PICKUP_STATE_ARRIVING); the other states
// move it by their own rules (see the cases).
void MovePickup(Pickup* self, f32 dt, s32 quiet)
{
    switch (self->state) {
    case PICKUP_STATE_ORBITING: {
        Vec4 v;
        Vec4 w;
        Mat3 m;
        Mat3 n;
        Mat3 p;
        PickupLead* lead = (PickupLead*)GetActiveSwitchedColliderData();
        v = *(Vec4*)g_pickupOrbitTarget;
        PlacedObject* o = lead->headingObject;
        f32 a = WrapAngle(ArctangentOfRatio(o->m110.r[0].y, o->m110.r[0].x)) + 15.707964f;
        v.x = a;
        f32 d = a - self->motionPos.x;
        if (__builtin_fabsf(d + 6.2831855f) < __builtin_fabsf(d)) {
            v.x = a + 6.2831855f;
        }
        f32* vel = &self->motionVel.x;
        f32* cur = &self->motionPos.x;
        for (s32 i = 0; i < 3; i++) {
            cur[i] = ApproachValueClampingVelocity(cur[i], vel[i], (&v.x)[i], dt, &g_pickupOrbitRamps[i * 4], &vel[i]);
        }
        u128 g = Vu0::Q(v);
        u128 c = Vu0::Q(self->motionPos);
        s32 same = IsNearlyEqual(Vu0::ToFloatMoved(g), Vu0::ToFloatMoved(c))
            && IsNearlyEqual(Vu0::ToFloatY(g), Vu0::ToFloatY(c))
            && IsNearlyEqual(Vu0::ToFloatZ(g), Vu0::ToFloatZ(c));
        if (same) {
            self->orbitSettled = 1;
        }
        ComputePolarOffset((Vec3*)&w, self->motionPos.x, self->motionPos.y, self->motionPos.z);
        *(Vu0::Vec*)&self->pos = Vu0::Add(Vu0::Vec::Of(lead->placementObject->v140), Vu0::Vec::Of(w));
        self->v150 = *(Vec4*)&g_zeroVector;
        Vu0::Q(w) = Vu0::Sub(Vu0::Q(lead->placementObject->v140), Vu0::Q(self->pos));
        w.z *= g_pickupAimZScale;
        BuildBasisFromX(&w, &m);
        BuildAxisAngleMatrix((const Vec4*)g_unitXVector, -2.5f, (Mat3*)&n);
        MulRotation(&m, m, n);
        f32 t = ApproachAngleWithRamp(self->spinAngle, 0.0f, dt, g_pickupRollRamp, 0);
        self->spinAngle = t;
        BuildAxisAngleMatrix((const Vec4*)&self->spinAxis.x, t, (Mat3*)&p);
        SetRotationProduct(self, p, m);
        break;
    }
    case PICKUP_STATE_ARRIVING: {
        Vec4 v;
        Vec4 w;
        Mat3 m;
        Mat3 n;
        Mat3* rot = &self->rot;
        PickupLead* lead = (PickupLead*)GetActiveSwitchedColliderData();
        f32 t = self->stateSince + g_pickupArriveTime - g_gameTime;
        ComputeObjectFrameAtTime(lead->timingObject, 0, t, &v, &m, 0, 0);
        MultiplyMatrices3x3(rot, &m, &n);
        f32 angle;
        MatrixToAxisAngle(&n, &angle, (Vec4*)&w.x);
        f32 k = dt / (t >? dt);
        BuildAxisAngleMatrix((const Vec4*)&w.x, angle * k, (Mat3*)&n);
        SetRotationProductRows(self, n, *rot);
        Vu0::Q(self->pos) = Vu0::MulXSum(Vu0::Q(v), Vu0::Scalar(k), Vu0::Q(self->pos), Vu0::Scalar(1.0f - k));
        break;
    }
    case PICKUP_STATE_PULLED: {
        Vec4 v;
        f32 t = g_player->caneModeEndTime - g_gameTime;
        t = t >? 0.0f;
        f32 k = dt / (t + dt);
        ComputeObjectFrameAtTime((PlacedObject*)g_player->caneTip, 0, t, &v, 0, 0, 0);
        Vu0::Q(self->pos) = Vu0::MulXSum(Vu0::Q(v), Vu0::Scalar(k), Vu0::Q(self->pos), Vu0::Scalar(1.0f - k));
        break;
    }
    default: {
        f32 drag;
        if (self->state == PICKUP_STATE_IDLE || self->state == PICKUP_STATE_VANISHING) {
            drag = g_pickupDragRate * dt + 1.0f;
        } else {
            drag = 1.0f;
        }
        Vu0::Q(self->motionVel) = Vu0::MulXSum(Vu0::Q(self->motionVel), Vu0::Scalar(drag), Vu0::Q(self->motionAccel), Vu0::Scalar(dt));
        Vu0::Q(self->motionPos) = Vu0::MulAddX(Vu0::Q(self->motionPos), Vu0::Q(self->motionVel), Vu0::Scalar(dt));
        Vu0::Q(self->pos) = Vu0::Q(self->motionPos);
        Vu0::Q(self->v150) = Vu0::Q(self->motionVel);
        break;
    }
    }
    PickupHost* h = (PickupHost*)self->host;
    if (h != 0 && h->anim != 0 && h->anim->desc->sources != 0) {
        Vec4 v;
        Vec4 off;
        Vec4 spin;
        Vec4 turn;
        Mat3 face;
        Mat3 r;
        Vu0::Q(v) = Vu0::Sub(Vu0::Q((*(Camera**)g_camera)->position), Vu0::Q(self->pos));
        v.z = 0.0f;
        BuildBasisFromXAndZHint(&v, (Vec4*)&g_unitZVector, &face);
        PickupAnim* an = ((PickupHost*)self->host)->anim;
        PickupSource* src = an->desc->sources->pos;
        if (src != 0) {
            src->vt->get(src, self, 0, &off, &spin, an->f14, an->f18);
            Vu0::Q(self->pos) = Vu0::Add(Vu0::Q(self->pos), Vu0::Rotate(face, Vu0::Q(off)));
            Vu0::Q(self->v150) = Vu0::Add(Vu0::Q(self->v150), Vu0::Rotate(face, Vu0::Q(spin)));
        }
        an = ((PickupHost*)self->host)->anim;
        src = an->desc->sources->rot;
        if (src != 0) {
            src->vt->get(src, self, 0, &r, &turn, an->f14, an->f18);
            SetRotationProduct(self, face, r);
            Vu0::Q(self->v160) = Vu0::Rotate(face, Vu0::Q(turn));
        }
    }
    PickupListFrame frame(&self->children);
    PlacedObject* head = *(PlacedObject**)frame.list;
    frame.cursor = (u8*)head + frame.next_off;
    PlacedObject* c = head;
    if (c != 0) {
        do {
            if (c->desc->flags & 1) {
                c->desc->step(c, dt, 1);
            }
            PlacedObject* next = *(PlacedObject**)frame.cursor;
            frame.cursor = (u8*)next + frame.next_off;
            c = next;
        } while (c != 0);
    }
    if (quiet == 0) {
        void (*fn)(BaseObject*) = self->desc->m12;
        if (fn != 0) {
            fn(self);
        }
    }
}

// False for a collider with the 0x8000 << 28 flag or whose root is of kind 5, 0x27, 0x3B, 0x40 or
// 0x2E; true otherwise.
s32 IsPickupBounceSurface(void* unused, Collider* self)
{
    u64 bit = 0x8000;
    bit <<= 28;
    if (self->flags538 & bit) {
        return 0;
    }
    if (IsObjectOfKind(self->root, 5) != 0 || IsObjectOfKind(self->root, 0x27) != 0 ||
        IsObjectOfKind(self->root, 0x3B) != 0 || IsObjectOfKind(self->root, 0x40) != 0 ||
        IsObjectOfKind(self->root, 0x2E) != 0) {
        return 0;
    }
    return 1;
}

// A hit CollectMeshHits gives (0x30 bytes): the surface's normal at 0x10, the depth at 0x20.
struct PickupMeshHit {
    u8 pad0[0x10];
    Vec4 normal;           // 0x10
    f32 depth;              // 0x20
    u8 pad24[0x30 - 0x24];
};

extern const f32 g_unitScale[4];
extern u8 g_unitXVector[];
struct FaceRef;
struct CollisionMesh;
struct MeshHitEntry;
extern const Vec4 g_unitZVector;
void GatherCollidersInBox(World* world, Collider* skip, Vec4* a, Vec4* b, s32 (*filter)(void*, Collider*), void* arg, s32* count, Collider*** out);

// Bounces the pickup off the surfaces around it: gathers the colliders in a box of its collision
// radius, finds the nearest triangle hit among the eligible ones and reflects its motion off that
// surface's normal.
void BouncePickupOffSurfaces(Pickup* self)
{
    typedef Vu0::Vec Vec;
    PushBackMemoryMark();
    f32 best = 0.0f;
    Vec4 lo;
    Vec4 hi;
    Vu0::Q(lo) = Vu0::MulAddX(Vec::Of(self->v140), Vec::Of(g_unitScale), Vec::Scalar(-self->collisionRadius)).q;
    Vu0::Q(hi) = Vu0::MulAddX(Vec::Of(self->v140), Vec::Of(g_unitScale), Vec::Scalar(self->collisionRadius)).q;
    Vec4 dir;
    Vec4 bestN;
    PickupMeshHit hits[8];
    s32 count;
    Collider** list;
    GatherCollidersInBox(self->world, 0, &lo, &hi, IsPickupBounceSurface, self, &count, &list);
    for (s32 i = 0; i < count; i++) {
        Collider* c = list[i];
        if (c->flags538 & 0x10000000000ULL) {
            f32 dist = Vu0::Distance(c->v140, self->v140) - c->radius3CC - self->collisionRadius;
            if (dist < best) {
                Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Sub(Vec::Of(self->motionPos), Vec::Of(c->v140)),
                                               Vec::Of(*(Vec4*)g_unitXVector)).q);
                if (Vu0::ToFloat(Vu0::Dot(Vec::Of(self->motionVel), Vec::Of(dir))) < 0.0f) {
                    best = dist;
                    bestN = dir;
                }
            }
        } else if (c->tree.nodes != 0) {
            s32 n = CollectMeshHits(&self->v140, self->collisionRadius, c->tree.count, (FaceRef*)c->tree.nodes, 0, &c->meshCopy, 8, (MeshHitEntry*)hits);
            for (s32 j = 0; j < n; j++) {
                PickupMeshHit* h = &hits[j];
                f32 depth = h->depth;
                if (depth < best && Vu0::ToFloat(Vu0::Dot(Vec::Of(self->motionVel), Vec::Of(h->normal))) < 0.0f) {
                    bestN = h->normal;
                    best = depth;
                }
            }
        }
    }
    f32 zero = 0.0f;
    if (best < zero) {
        Vec4 along;
        Vec4 across;
        Vec4 motion;
        if (0.7f < bestN.z && self->state == PICKUP_STATE_FALLING) {
            SplitVectorAlongAxis(&self->motionVel, &g_unitZVector, &along, &across);
            Vu0::Q(motion) = Vu0::MulXSum(Vec::Of(along), Vec::Scalar(-self->bounceRetention), Vec::Of(across),
                                          Vec::ScalarAt(self->slideRetention)).q;
            if (self->landed == 0) {
                s32 low = Vu0::ToFloat(Vu0::Dot(Vec::Of(motion), Vec::Of(bestN))) < self->minBounceSpeed;
                if (low) {
                    across.z = zero >? across.z;
                    Vu0::Q(motion) = Vu0::MulAddX(Vec::Of(across), Vec::Of(g_unitZVector), Vec::Scalar(self->minBounceSpeed)).q;
                    self->landed = 1;
                }
            }
        } else {
            SplitVectorAlongAxis(&self->motionVel, &bestN, &along, &across);
            Vu0::Q(motion) = Vu0::MulXSum(Vec::Of(along), Vec::Scalar(-self->bounceRetention), Vec::Of(across),
                                          Vec::ScalarAt(self->slideRetention)).q;
        }
        Vu0::Q(self->motionPos) = Vu0::MulAddX(Vec::Of(self->motionPos), Vec::Of(bestN), Vec::Scalar(-best)).q;
        self->motionVel = motion;
    }
    PopBackMemoryMark();
}

struct ActivePickupData {
    s32 active;
    u8 pad04[0x14 - 0x04];
    f32 triggerRadius;
    PlacedObject* trackedObject;
};

void* GetActiveSwitchedColliderData(void);

// Collects a collectible pickup that Sly reaches: within the player's own reach, or, for a coin while
// the saved world bit 0x20 is set, coming toward him within g_pickupTouchRadius (the Coin Magnet
// page [inference: the bit is the page's]), or when his mesh touches it.
void CollectPickupNearPlayer(Pickup* self)
{
    Vec4 hit[3];
    Vec4 p0;
    Vec4 p1;
    if (self->collectible != 0) {
        ActivePickupData* d = (ActivePickupData*)GetActiveSwitchedColliderData();
        if (d->active != 0 && d->trackedObject != 0) {
            Vec4* pos = &self->v140;
            f32 r = g_pickupTouchRadius;
            u128 diff = Vu0::Sub(Vu0::Q(self->v140), Vu0::Q(d->trackedObject->v140));
            f32 sq = Vu0::ToFloatMoved(Vu0::Dot(diff, diff));
            if (!(r * r < sq)) {
                f32 reach = d->triggerRadius;
                if (sq < reach * reach) {
                    self->desc02()->m2F(self, PICKUP_STATE_COLLECTED);
                    return;
                }
                if ((GetUsableVaultRewards() & VAULT_REWARD_COIN_MAGNET) != 0 && IsObjectOfKind(self, PICKUP_CLASS_COIN) != 0) {
                    ComputeObjectMotionInFrame(d->trackedObject, 0, &d->trackedObject->v140, &p0, 0, 0, 0);
                    ComputeObjectMotionInFrame(self, 0, pos, &p1, 0, 0, 0);
                    u128 dd = Vu0::Sub(Vu0::Q(self->v140), Vu0::Q(d->trackedObject->v140));
                    u128 fb = *(const u128*)&g_zeroVector;
                    u128 rel = Vu0::Sub(Vu0::Q(p1), Vu0::Q(p0));
                    u128 dir = Vu0::NormalizeOrMoved(dd, fb);
                    if (-50.0f < Vu0::ToFloat(Vu0::Dot(rel, dir))) {
                        self->desc02()->m2F(self, PICKUP_STATE_COLLECTED);
                        return;
                    }
                }
                PlacedObject* o = d->trackedObject;
                if ((o->desc->flags & 2) != 0 && ((Collider*)o)->tree.nodes != 0) {
                    if (CollectMeshHits(pos, self->touchRadius, ((Collider*)o)->tree.count, (FaceRef*)(((Collider*)o)->tree.nodes), 0, &((Collider*)o)->meshCopy, 1, (MeshHitEntry*)hit) != 0) {
                        self->desc02()->m2F(self, PICKUP_STATE_COLLECTED);
                    }
                }
            }
        }
    }
}

// An event that strikes (OBJECT_EVENT_FLAG_STRIKE, which a pickup's bytes give every attack but
// Dive Collection's landing) collects a collectible pickup; always returns 1.
s32 HandlePickupContact(Pickup* self, ObjectEvent* ev)
{
    if (self->collectible != 0) {
        if (ev->eventFlags & OBJECT_EVENT_FLAG_STRIKE) {
            self->desc02()->m2F(self, PICKUP_STATE_COLLECTED);
        }
    }
    return 1;
}


extern f32 g_pickupGlintInterval;
extern f32 g_gameClock[];
extern Player* g_player;
void BouncePickupOffSurfaces(Pickup* self);
void CollectPickupNearPlayer(Pickup* self);
void RemoveLuckyCharmPickups(World* self);
void* GetActiveSwitchedColliderData(void);
extern World* g_currentWorld;

// Per-frame update of a pickup: updates the placed object and moves it, and does what its state
// asks (see the cases). As its face turns past the camera's plane it may (by glintChance, at most
// once per g_pickupGlintInterval) start an effect at the anchor on the side the camera faces.
void UpdatePickup(Pickup* self, f32 dt)
{
    s32 below = 1;
    Vec4 d;
    UpdatePlacedObject(self, dt);
    TransformDirectionBetweenFrames(self, 0, &g_pickupFacingDirection, &d);
    if (!(Vu0::ToFloat(Vu0::Dot(Vu0::Q(d), Vu0::Q(*(Vec4*)(*(Camera**)g_camera)->rotationRow1))) < 0.0f)) {
        below = 0;
    }
    if (below != self->belowCameraPlane) {
        if (RandomFloatInRange(0.0f, 1.0f) < self->glintChance && g_pickupGlintInterval < g_gameClock[1] - self->lastGlintTime) {
            PlacedObject* at;
            if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(d), Vu0::Q(*(Vec4*)(*(Camera**)g_camera)->rotation))) < 0.0f) {
                at = self->glintAnchorAway;
            } else {
                at = self->glintAnchorToward;
            }
            if (at != 0) {
                Effect* e = CreateEffect(0x19, 0);
                if (e != 0) {
                    f32 one = 1.0f;
                    self->lastGlintTime = g_gameClock[1];
                    ((void (*)(Effect*, void*, s32, f32))e->vt->m00)(e, (u8*)&at->link40, 0, one);
                    e->p120 = self;
                    e->life = 1.5f / (one >? __builtin_fabsf(self->v160.z));
                }
            }
        }
        self->belowCameraPlane = below;
    }
    if (self->state == PICKUP_STATE_PULLED && self->countListener != 0) {
        self->countAccum = self->countAccum + dt * self->countRate;
        if (1.0f <= self->countAccum) {
            ListenerMessage msg;
            msg.units = (s32)self->countAccum;
            msg.state = 0x81;
            msg.sender = self;
            self->countListener->vtbl[31](self->countListener, &msg);
            self->countAccum = self->countAccum - (f32)(s32)self->countAccum;
        }
    }
    switch (self->state) {
    case PICKUP_STATE_IDLE:
        if (10000.0f < Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->motionVel), Vu0::Q(self->motionVel)))) {
            BouncePickupOffSurfaces(self);
        }
        CollectPickupNearPlayer(self);
        break;
    case PICKUP_STATE_FALLING:
        if (g_pickupFallTimeout < g_gameClock[1] - self->stateSince) {
            self->desc02()->m2F(self, PICKUP_STATE_GONE);
            break;
        }
        if (self->landed != 0 && self->motionVel.z < 25.0f) {
            self->landed = 0;
            self->desc02()->m2F(self, PICKUP_STATE_IDLE);
            break;
        }
        BouncePickupOffSurfaces(self);
        if (!(1.0f < g_gameClock[1] - self->stateSince)) {
            break;
        }
        self->joinedObject->desc->m02(self->joinedObject);
    case PICKUP_STATE_VANISHING:
        CollectPickupNearPlayer(self);
        break;
    case PICKUP_STATE_ORBITING:
        if (*(s32*)GetActiveSwitchedColliderData() == 0) {
            self->desc02()->m2F(self, PICKUP_STATE_FALLING);
        } else if (self->orbitSettled != 0) {
            self->desc02()->m2F(self, PICKUP_STATE_ARRIVING);
        }
        break;
    case PICKUP_STATE_ARRIVING: {
        s32* active = (s32*)GetActiveSwitchedColliderData();
        if (*active != 0) {
            GameProgress* g = g_saveData;
            if (g->luckyCharms < GetMaxLuckyCharms()) {
                goto charmArrives;
            }
        }
        {
            PlacedObject* o = (PlacedObject*)active[6];
            Vec4 v;
            Vu0::Q(v) = Vu0::Add(Vu0::Vec::Of(o->v150), Vu0::Rotate(o->rot, Vu0::Vec::Of(g_charmPushOffOffset))).q;
            self->desc02()->m20(self, &v);
            self->desc02()->m2F(self, PICKUP_STATE_FALLING);
        }
        break;
    charmArrives:
        if (g_pickupArriveTime < g_gameTime - self->stateSince) {
            g_saveData->luckyCharms++;
            self->desc02()->m2F(self, PICKUP_STATE_GONE);
            RemoveLuckyCharmPickups(g_currentWorld);
        }
        break;
    }
    case PICKUP_STATE_PULLED:
        if (g_player->caneModeEndTime <= g_gameTime) {
            self->desc02()->m2F(self, PICKUP_STATE_COLLECTED);
        }
        break;
    }
    ClearRootTries(self);
}

// States 4 and 5 scale the drawn object by a curve of the time in the state: each arm evaluates
// it and splats it itself, so cross-jumping leaves only the arms' own loads in them.
Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);

// Draw hook that scales an awarded lucky charm: while orbiting the scale grows (over
// g_pickupGrowTime seconds from the state's start) or shrinks and is applied to the draw
// transform; does nothing for objects flagged hidden (bit 32).
void ApplyPickupScale(Pickup* self, void* a, void* m)
{
    if (self->flags & (1ULL << 32)) return;
    s32 state = self->state;
    switch (state) {
    case PICKUP_STATE_ORBITING:
    case PICKUP_STATE_ARRIVING: {
        DrawTransform t;
        Quad16 scale;
        Mat4A s;
        f32 k;
        if (state == PICKUP_STATE_ORBITING) {
            f32 v = (g_gameTime - self->stateSince) / g_pickupGrowTime;
            f32 lo = 0.0f;
            f32 hi = 1.0f;
            f32 x;
            if (v < lo) x = lo;
            else if (hi < v) x = hi;
            else x = v;
            f32* c = g_pickupGrowScaleCurve;
            k = c[0];
            k += x * (c[1] + x * c[2]);
            Vu0::Q(scale) = Vu0::Splat(k);
            } else {
            f32 v = (g_gameTime - self->stateSince) / g_pickupArriveTime;
            f32 lo = 0.0f;
            f32 hi = 1.0f;
            f32 x;
            if (v < lo) x = lo;
            else if (hi < v) x = hi;
            else x = v;
            f32* c = g_pickupArriveScaleCurve;
            k = c[0];
            k += x * (c[1] + x * c[2]);
            Vu0::Q(scale) = Vu0::Splat(k);
            }
        BuildScaledTransformMatrix((f32*)g_zeroVector, (f32 (*)[4])g_identityMatrix, (f32*)&scale, (f32 (*)[4])&s);
        BuildPlacedObjectTransform(self, (Quad16*)m, (ScaledTransform*)&t);
        *(Mat4A*)&t = MultiplyMatrices(*(Mat4A*)&t, s);
        m = &t;
        break;
    }
    }
    ApplyPlacedObjectTransform(self, (Camera*)a, (ScaledTransform*)m);
}


extern f32 g_gameTime;
extern u8 g_unitXVector[];
void* GetActiveSwitchedColliderData(void);
struct StateGraph;
// The pickup's state setter (slot 47; the subclasses' setters end in it): leaving a state that has
// no motion of its own (none, gone, orbiting, arriving) takes up the object's position and
// velocity; then it sets the new state's motion, enables or disables the class 0x75 object, hides
// it when gone (back to the pool when dropped) and starts or stops the state walker on the state's
// key (0x260 to 0x263, or idleEvent at rest).
void SetPickupState(Pickup* self, s32 state)
{
    s32 event = -1;
    if (self->state == state) {
        return;
    }
    void* active = GetActiveSwitchedColliderData();
    if (state != PICKUP_STATE_IDLE && state != PICKUP_STATE_VANISHING) {
        self->desc->m15(self, 0);
    }
    switch (self->state) {
    case PICKUP_STATE_NONE:
    case PICKUP_STATE_GONE:
    case PICKUP_STATE_ORBITING:
    case PICKUP_STATE_ARRIVING:
        self->motionPos = self->pos;
        self->motionVel = self->v150;
        break;
    default:
        break;
    }
    if ((u32)state < 8) {
        switch (state) {
        case PICKUP_STATE_IDLE: {
            s32 saved = self->idleEvent;
            self->motionAccel = *(Vec4*)g_zeroVector;
            event = 0x261;
            if (saved != -1) {
                event = saved;
            }
            break;
        }
        case PICKUP_STATE_PULLED:
            event = 0x262;
            self->motionAccel = *(Vec4*)g_zeroVector;
            break;
        case PICKUP_STATE_FALLING:
            event = 0x260;
            self->motionAccel = *(Vec4*)g_pickupFallAcceleration;
            break;
        case PICKUP_STATE_GONE:
            if (self->notPooled == 0) {
                self->pooled = (void*)1;
            }
            self->desc->m03(self);
            break;
        case PICKUP_STATE_ORBITING: {
            Vec4 dir;
            Mat3 m10;
            Mat3 m40;
            ConvertOffsetToCylindrical(&self->v140, &((PickupLead*)active)->placementObject->v140, &self->motionPos.x, &self->motionPos.y, &self->motionPos.z);
            self->motionVel = *(Vec4*)g_awardedCharmStartVelocity;
            self->motionAccel = *(Vec4*)g_zeroVector;
            Vu0::Q(dir) = Vu0::Sub(Vu0::Q(((PickupLead*)active)->placementObject->v140), Vu0::Q(self->v140));
            dir.z = dir.z * g_pickupAimZScale;
            BuildBasisFromX(&dir, &m10);
            BuildAxisAngleMatrix((const Vec4*)g_unitXVector, -2.5f, (Mat3*)&m40);
            MulRotationRowsX(&m10, m10, m40);
            MultiplyMatrices3x3(&m10, &self->m110, &m40);
            MatrixToAxisAngle(&m40, &self->spinAngle, &self->spinAxis);
            self->orbitSettled = 0;
            break;
        }
        case PICKUP_STATE_ARRIVING:
            Vu0::Q(self->motionPos) = Vu0::Sub(Vu0::Q(self->v140), Vu0::Q(((PickupLead*)active)->placementObject->v140));
            self->motionVel = self->motionAccel = *(Vec4*)g_zeroVector;
            break;
        case PICKUP_STATE_VANISHING:
            event = 0x263;
            self->motionAccel = *(Vec4*)g_zeroVector;
            break;
        default:
            break;
        }
    }
    if (state == PICKUP_STATE_IDLE || state == PICKUP_STATE_VANISHING) {
        BaseObject* obj = self->joinedObject;
        if (obj != 0) {
            obj->desc->m02(obj);
        } else {
            obj->desc->m03(0);
        }
    } else {
        BaseObject* obj = self->joinedObject;
        if (obj != 0) {
            obj->desc->m03(obj);
        }
    }
    // a field access here changes retail's code
    *(s32*)((u8*)self + 0x2D0) = state;
    *(f32*)((u8*)self + 0x2D4) = g_gameTime;
    if (event != -1) {
        void* h = self->host;
        if (h == 0) {
            void* made = CreateStateWalker((StateGraph*)(self->stateGraph), self, event, 0);
            self->host = made;
            if (0.0f < self->walkerTimeOffset) {
                AdvanceStateWalkerTime((StateWalker*)made, self->walkerTimeOffset);
            }
        } else {
            SetStateWalkerTarget((StateWalker*)h, event);
        }
    } else {
        void* h = self->host;
        if (h != 0) {
            DestroyStateWalker((StateWalker*)h);
            self->host = 0;
        }
    }
}


// Initialises a coin: its radii, speeds and retention factors, and a dropped coin's life of 8 to
// 10 seconds.
void InitCoinPickup(CoinPickup* self)
{
    InitPickup(self);
    f32 k = 50.0f;
    self->collisionRadius = 45.0f;
    self->f344 = 250.0f;
    self->minBounceSpeed = self->touchRadius = k;
    self->slideRetention = 0.6f;
    self->bounceRetention = 0.75f;
    self->glintChance = 0.25f;
    self->lifetimeMin = 8.0f;
    self->lifetimeMax = 10.0f;
}

// Ends a coin's vanish: gone.
void FinishCoinVanish(CoinPickup* self)
{
    self->desc02()->m2F(self, PICKUP_STATE_GONE);
}

// Passes the notification on. When its state walker reports (kind 0x14) that it reached the vanish
// key 0x263, tells the world's end listener and queues FinishCoinVanish.
void HandleCoinPickupNotification(CoinPickup* self, s32 kind, void* target)
{
    NotifyFrame fr;
    HandlePlacedObjectNotification(self, kind, target);
    if (kind != 0x14) return;
    if (target != self->host) return;
    GetStateWalkerCurrentKey((StateWalker*)target, &fr.code);
    if (fr.code != 0x263) return;
    BaseObject* obj = self->world->endListener;
    if (obj != 0) {
        fr.note.state = 1;
        fr.note.sender = self;
        obj->desc->m1B(obj, &fr.note);
    }
    AppendQueuedCall(self->world, (void*)(void (*)(void*))FinishCoinVanish, self, 0, 0);
}

// Updates a coin; a dropped one at rest counts its life down by the frame time (not while the
// display mode is 2) and starts vanishing when it runs out.
void UpdateCoinPickup(CoinPickup* self, f32 dt)
{
    UpdatePickup(self, dt);
    if (self->state != PICKUP_STATE_IDLE) return;
    if (self->pooled == 0) return;
    if (g_displayMode != 2) {
        self->lifetimeLeft = self->lifetimeLeft - g_frameDt;
    }
    if (self->lifetimeLeft <= 0.0f) {
        self->desc02()->m2F(self, PICKUP_STATE_VANISHING);
    }
}

// Gives Sly the lucky charm his 100th coin bought (CollectCoin sets this as the coin counter's done
// callback). A free charm pickup (class 0x56) is launched from a fixed point on the screen
// (g_awardedCharmScreenPoint) and flies to him; the charm counts once it arrives
// (UpdatePickup, state 5). With no pickup free the charm is added at once.
void AwardLuckyCharm(World* world)
{
    LuckyCharmPickup* charm;
    s32 launchPoint[4];
    GameProgress* save;
    s32 maxCharms;
    s32 charms;

    if (GatherFreePickups(world, PICKUP_CLASS_LUCKY_CHARM, 1, (Pickup**)&charm) == 0) {
        save = g_saveData;
        maxCharms = GetMaxLuckyCharms();
        charms = save->luckyCharms + 1;
        charms = (charms < maxCharms) ? charms : maxCharms;
        g_saveData->luckyCharms = charms;
    } else {
        charm->desc->m02(charm);
        charm->desc->m15(charm, 0);
        UnprojectCameraPoint(*(Camera**)g_camera, g_awardedCharmScreenPoint, (Vec4*)launchPoint);
        charm->desc02()->m1D(charm, (Vec4*)launchPoint);
        charm->desc02()->m1E(charm, (Mat3*)g_identityMatrix);
        charm->desc02()->m20(charm, (Vec4*)g_zeroVector);
        charm->desc02()->m21(charm, (Vec4*)g_zeroVector);
        charm->desc02()->m2F(charm, PICKUP_STATE_ORBITING);
        *(PickupQuad*)&charm->motionVel = g_awardedCharmVelocity;
        QueryValueListMask((ValueListObject*)world->valueListObject, charm->boundRadius, (u128*)&charm->v140, &charm->visibilityMask);
    }
}

// Gives Sly the extra life his 100th coin bought (CollectCoin sets this as the coin counter's done
// callback), up to 99 lives.
void AddLife(void)
{
    GameProgress* save = g_saveData;
    s32 lives = 99;
    if (save->lives + 1 <= 98) lives = save->lives + 1;
    save->lives = lives;
}

// Adds a coin. Every 100 coins buy a lucky charm while Sly wears fewer than the most he can
// (GetMaxLuckyCharms, 2), or else an extra life while he has fewer than 99 lives. With 99 lives
// the count stops at 99. The reward comes once the coin counter on screen has counted down to 0:
// the counter's done callback launches the charm pickup (AwardLuckyCharm) or adds the
// life (AddLife).
//
// A coin (class 0x58) calls this when its collect effect ends (g_coinCollectEffectParams), or at once
// when no effect was free (SetCoinPickupState).
void CollectCoin(CoinPickup* coin)
{
    GameProgress* save = g_saveData;
    if (++save->coins >= 100) {
        if (save->luckyCharms < GetMaxLuckyCharms()) {
            g_saveData->coins = 0;
            // The counter's rate. Retail stores this one unaligned (swl/swr), which the packed view
            // gives.
            ((CaptionBoxView*)&g_coinCountCaption)->rate = 250.0f;
            g_coinCountCaption.onDone = (void (*)(void*))AwardLuckyCharm;
            g_coinCountCaption.doneArg = coin->world;
            return;
        }
        if (g_saveData->lives < 99) {
            g_saveData->coins = 0;
            g_coinCountCaption.rate = 250.0f;
            g_coinCountCaption.doneArg = 0;
            g_coinCountCaption.onDone = (void (*)(void*))AddLife;
            g_livesCaption.vt->show(&g_livesCaption);
        } else {
            g_saveData->coins = 99;
        }
    }
}

// The coin's state setter: at rest, a dropped coin draws its life; collected, it starts the collect
// effect (class 0x10) that ends in CollectCoin, or calls CollectCoin when no effect is free, shows
// the coin counter, plays sound 0x78, tells its listener and is gone.
void SetCoinPickupState(CoinPickup* self, s32 mode)
{
    CoinPickup* s = self;
    if (s->state != mode) {
        switch (mode) {
        case PICKUP_STATE_IDLE:
            if (s->pooled != 0) {
                s->lifetimeLeft = RandomFloatInRange(s->lifetimeMin, s->lifetimeMax);
            }
            break;
        case PICKUP_STATE_COLLECTED:
                Effect* n = CreateEffect(0x10, 0);
                if (n != 0) {
                    n->params = (const T219C_Params*)g_coinCollectEffectParams;
                    n->p134 = self;
                    n->vt->m00(n, &s->v140, 1.0f, 0);
                    n->p20 = self;
                    n->rotation[0] = s->m110.r[0];
                    n->rotation[1] = s->m110.r[1];
                    n->rotation[2] = s->m110.r[2];
                } else {
                    CollectCoin(self);
                }
                g_coinCountCaption.vt->show(&g_coinCountCaption);
                f32 z = 0.0f;
                StartSoundEffect(0x78, 0, 0, 0, 3000.0f, 300.0f, 1.0f, z, z, 0, 0);
                if (s->collectListener != 0) {
                    ListenerMessage msg;
                    msg.state = 1;
                    msg.sender = self;
                    s->collectListener->vtbl[31](s->collectListener, &msg);
                }
                mode = PICKUP_STATE_GONE;
            break;
        }
        SetPickupState(self, mode);
    }
}

// Initialises a lucky charm pickup: its radii, speeds and retention factors.
void InitLuckyCharmPickup(LuckyCharmPickup* self)
{
    LuckyCharmPickup* o = self;
    InitPickup(o);
    f32 k60 = 60.0f;
    f32 k300 = 300.0f;
    f32 k075 = 0.75f;
    f32 k05 = 0.5f;
    f32 k035 = 0.35f;
    o->glintChance = k035;
    o->f344 = k300;
    o->slideRetention = k075;
    o->bounceRetention = k05;
    o->collisionRadius = k60;
    o->i348 = 0;
    o->touchRadius = k60;
}

// The lucky charm's state setter: collected, it plays sound 0x74, sends script event 2 and orbits
// Sly; the charm counts when it reaches him (UpdatePickup).
void SetLuckyCharmPickupState(LuckyCharmPickup* self, s32 state)
{
    if (self->state == state) return;
    if (state == PICKUP_STATE_COLLECTED) {
        StartSoundEffect(0x74, 0, self, 0, 1500.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        state = PICKUP_STATE_ORBITING;
        TriggerScriptEvent(self, 2, 0, 0);
    }
    SetPickupState(self, state);
}

// Initialises a treasure key: its radii, speeds and retention factors; it starts gone when the
// level's key is already found.
void InitTreasureKey(TreasureKey* self)
{
    TreasureKey* o = self;
    InitPickup(o);
    f32 k35 = 35.0f;
    f32 k06 = 0.6f;
    f32 k500 = 500.0f;
    f32 k250 = 250.0f;
    f32 k075 = 0.75f;
    LevelRecord* fl = g_currentLevel;
    o->touchRadius = o->collisionRadius = k35;
    o->f344 = k500;
    o->minBounceSpeed = k250;
    o->bounceRetention = o->slideRetention = k06;
    o->glintChance = k075;
    if (fl->flags & 2) {
        o->initialState = PICKUP_STATE_GONE;
    }
}

// The treasure key's state setter: collected, it records the level's key and counts it in the
// episode (once; not when the running code checksum failed, g_memoryChecksumFailed), shows the key counter,
// tells the player (m4E), sends script event 2, resets the assist level and extra-life meter and saves the game.
void SetTreasureKeyState(TreasureKey* self, s32 state)
{
    if (self->state == state) return;
    if (state == PICKUP_STATE_COLLECTED) {
        LevelRecord* fl = g_currentLevel;
        s32 bits = fl->flags;
        if ((bits & 2) == 0) {
            EpisodeRecord* cx = g_currentEpisode;
            fl->flags = bits | 2;
            s32 g = g_memoryChecksumFailed; s32 old = cx->keysFound; cx->keysFound = old + 1; if (g != 0) cx->keysFound = old;
        }
        g_keyCountCaption.vt->show(&g_keyCountCaption);
        SwitchedCollider* r = GetActiveSwitchedCollider();
        if (r != 0) {
            r->desc05()->m4E(r, 0, self);
        }
        TriggerScriptEvent(self, 2, 0, 0);
        state = PICKUP_STATE_GONE;
        ResetAssist((AssistController*)g_assistController);
        StartMemoryCardSave((MemoryCard*)g_memoryCard);
    }
    SetPickupState(self, state);
}

// Initialises the Master Thief Sprint's hourglass: its radii, speeds and retention factors; it starts
// gone unless the sprint caption is active (g_timerCaptionActive, SprintCaption::active: a sprint can be
// started).
void InitSprintHourglass(SprintHourglass* self)
{
    InitPickup(self);
    self->collisionRadius = 60.0f;
    self->touchRadius = 60.0f;
    self->f344 = 500.0f;
    self->slideRetention = 0.6f;
    self->minBounceSpeed = 250.0f;
    self->bounceRetention = 0.6f;
    self->glintChance = 0.75f;
    if (*(s32*)g_timerCaptionActive == 0) {
        self->initialState = PICKUP_STATE_GONE;
    }
}

// Starts the hourglass and remembers it in g_sprintHourglass.
void StartSprintHourglass(SprintHourglass* self)
{
    StartPickup(self);
    g_sprintHourglass = self;
}

// Ends the hourglass's vanish: gone.
void FinishSprintHourglassVanish(SprintHourglass* self)
{
    self->desc02()->m2F(self, PICKUP_STATE_GONE);
}

// As HandleCoinPickupNotification, for the hourglass: queues FinishSprintHourglassVanish.
void HandleSprintHourglassNotification(SprintHourglass* self, s32 kind, void* msg)
{
    NotifyFrame fr;
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind != 0x14) return;
    if (msg != self->host) return;
    GetStateWalkerCurrentKey((StateWalker*)msg, &fr.code);
    if (fr.code != 0x263) return;
    BaseObject* dev = self->world->endListener;
    if (dev != 0) {
        fr.note.state = 1;
        fr.note.sender = self;
        dev->desc->m1B(dev, &fr.note);
    }
    AppendQueuedCall(self->world, (void*)FinishSprintHourglassVanish, self, 0, 0);
}

// Updates the hourglass; at rest it starts vanishing once the game clock reaches the world's
// deadlineTime.
void UpdateSprintHourglass(SprintHourglass* self, f32 dt)
{
    UpdatePickup(self, dt);
    if (self->state != PICKUP_STATE_IDLE) return;
    if (self->world->deadlineTime <= g_gameTime) self->desc02()->m2F(self, PICKUP_STATE_VANISHING);
}

// The hourglass's state setter: collected, it starts the Master Thief Sprint (SetBestTimeState,
// SPRINT_CAPTION_STATE_RUNNING), tells its listener and is gone.
void SetSprintHourglassState(SprintHourglass* self, s32 mode)
{
    ListenerMessage msg;
    if (self->state == mode) return;
    if (mode == PICKUP_STATE_COLLECTED) {
        SetBestTimeState(&g_timerCaption, SPRINT_CAPTION_STATE_RUNNING);
        PickupListener* dev = self->collectListener;
        if (dev != 0) {
            msg.state = mode;
            msg.sender = self;
            dev->vtbl[31](dev, &msg);
        }
        mode = PICKUP_STATE_GONE;
    }
    SetPickupState(self, mode);
}

// Comparison for a sort into descending order: 1 when the first is smaller, else -1.
s32 CompareFloatsDescending(const f32* first, const f32* second)
{
    s32 result = -1;
    if (*first < *second) result = 1;
    return result;
}

// A candidate GatherFreePickups sorts: its squared distance from the point of view, and the object.
struct Candidate_00148938 {
    union {
        f32 dist;
        u32 bits;
    };
    Pickup* obj;
};

void SortElements(void* base, u32 n, u32 size, s32 (*compare)(const void* x, const void* y));

// Fills out with up to max pickups of class kind from the pool of dropped ones (Pickup::pooled):
// gone ones first, then the farthest from the viewer (the player, or else the camera), so a pickup
// still in view is reused last. Returns how many.
s32 GatherFreePickups(World* self, s32 kind, s32 max, Pickup** out)
{
    Vec4 origin;
    Candidate_00148938* recs;
    s32 n;
    if (max == 0) {
        return 0;
    }
    PushBackMemoryMark();
    SwitchedCollider* viewer = GetActiveSwitchedCollider();
    Vec4* src;
    if (viewer != 0) {
        src = &viewer->v140;
    } else {
        src = (Vec4*)(*(Camera**)g_camera)->position;
    }
    origin = *src;
    n = 0;
    recs = (Candidate_00148938*)AllocateBackMemory(CountListItems(&self->pickupList) * 8);
    for (Pickup* p = (Pickup*)self->pickupList.head; p != 0; p = p->nextPickup) {
        if (p->pooled != 0 && ((BaseObjectDescriptor*)p->desc)->id == kind) {
            Candidate_00148938* r = &recs[n++];
            r->obj = p;
            if (p->state == PICKUP_STATE_GONE) {
                r->dist = 3.4028234663852886e+38f;
            } else {
                u128 d = Vu0::Sub(Vu0::Q(origin), Vu0::Q(p->v140));
                r->bits = Vu0::ToBits(Vu0::Dot(d, d));
            }
        }
    }
    SortElements(recs, n, 8, (s32 (*)(const void*, const void*))CompareFloatsDescending);
    if (n < max) {
        max = n;
    }
    for (s32 i = 0; i < max; i++) {
        out[i] = recs[i].obj;
    }
    PopBackMemoryMark();
    return max;
}

// Drops n pickups of class kind from the pool (GatherFreePickups) around a point: evenly around a
// circle from a random angle, each at a random radius and height, falling. Coins and extra lives
// from breakables and guards come this way. The pickups are written into out when it is given.
s32 ScatterPickups(World* self, s32 kind, Vec4* point, s32 n, Pickup** out)
{
    Pickup** p;
    s32 i;
    s32 count;
    f32 ang;
    f32 step;
    PushBackMemoryMark();
    if (out == 0) {
        out = AllocateBackMemory(n * 4);
    }
    count = GatherFreePickups(self, kind, n, out);
    i = 0;
    step = 6.2831855f / (f32)n;
    ang = RandomFloatInRange(0.0f, 6.2831855f);
    {
        for (; i < count;) {
            Pickup* o = out[i];
            u8* q = (u8*)&o->motionVel;
            f32 a;
            f32 b;
            o->desc->m02(o);
            o->desc->m15(o, 0);
            o->desc02()->m1D(o, point);
            o->desc02()->m1E(o, (Mat3*)g_identityMatrix);
            o->desc02()->m20(o, (Vec4*)g_zeroVector);
            o->desc02()->m21(o, (Vec4*)g_zeroVector);
            o->walkerTimeOffset = (f32)i * g_scatterStagger;
            o->landed = 0;
            i++;
            o->desc02()->m2F(o, PICKUP_STATE_FALLING);
            a = RandomFloatInRange(g_scatterSpeedRange[0], g_scatterSpeedRange[1]);
            b = RandomFloatInRange(g_scatterLiftRange[0], g_scatterLiftRange[1]);
            ComputePolarOffset((Vec3*)q, ang, a, b);
            ang += step;
            QueryValueListMask((ValueListObject*)self->valueListObject, o->boundRadius, (u128*)&o->v140, &o->visibilityMask);
        }
    }
    PopBackMemoryMark();
    return count;
}

// Takes the level's lucky charm pickups (class 0x56) away, by putting them in state 2, once Sly
// wears as many charms as he can or a Master Thief Sprint is running. A Deadly Dance (level 0x308,
// the fight with Mz. Ruby) keeps them.
void RemoveLuckyCharmPickups(World* world)
{
    GameProgress* save = g_saveData;
    if (((save->episodeIndex << 8) | save->levelIndex) == 0x308) return;
    s32 maxCharms = GetMaxLuckyCharms();
    if (save->luckyCharms < maxCharms) {
        if (g_timerCaptionState < SPRINT_CAPTION_STATE_RUNNING) return;
    }
    Pickup* pickup = (Pickup*)world->pickupList.head;
    if (pickup == 0) return;
    do {
        if (IsObjectOfKind(pickup, PICKUP_CLASS_LUCKY_CHARM) != 0) {
            pickup->desc02()->m2F(pickup, PICKUP_STATE_GONE);
        }
        pickup = pickup->nextPickup;
    } while (pickup != 0);
}

// Initialises an extra life: its radii, speeds and retention factors, and a dropped life's life of
// 4 to 6 seconds.
void InitExtraLifePickup(ExtraLifePickup* self)
{
    InitPickup(self);
    f32 k = 50.0f;
    self->collisionRadius = 45.0f;
    self->f344 = 250.0f;
    self->minBounceSpeed = self->touchRadius = k;
    self->slideRetention = 0.05f;
    self->bounceRetention = 0.5f;
    self->lifetimeMin = 4.0f;
    self->i320 = 0;
    self->lifetimeMax = 6.0f;
}

// Ends an extra life's vanish: gone.
void FinishExtraLifeVanish(ExtraLifePickup* self)
{
    self->desc02()->m2F(self, PICKUP_STATE_GONE);
}

// As HandleCoinPickupNotification, for an extra life: queues FinishExtraLifeVanish.
void HandleExtraLifePickupNotification(ExtraLifePickup* self, s32 kind, void* msg)
{
    NotifyFrame fr;
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind != 0x14) return;
    if (msg != self->host) return;
    GetStateWalkerCurrentKey((StateWalker*)msg, &fr.code);
    if (fr.code != 0x263) return;
    BaseObject* dev = self->world->endListener;
    if (dev != 0) {
        fr.note.state = 1;
        fr.note.sender = self;
        dev->desc->m1B(dev, &fr.note);
    }
    AppendQueuedCall(self->world, (void*)(void (*)(void*))FinishExtraLifeVanish, self, 0, 0);
}

// Updates an extra life; a dropped one at rest counts its life down by the frame time (not while
// the display mode is 2) and starts vanishing when it runs out.
void UpdateExtraLifePickup(ExtraLifePickup* self, f32 dt)
{
    UpdatePickup(self, dt);
    if (self->state != PICKUP_STATE_IDLE) return;
    if (self->pooled == 0) return;
    if (g_displayMode != 2) {
        self->lifetimeLeft = self->lifetimeLeft - g_frameDt;
    }
    if (self->lifetimeLeft <= 0.0f) {
        self->desc02()->m2F(self, PICKUP_STATE_VANISHING);
    }
}

// Adds the life an extra-life pickup (class 0x57) gives, up to 99, and shows the lives counter
// counting up to it. The pickup calls this when its collect effect ends (g_extraLifeCollectEffectParams),
// or at once when no effect was free (SetExtraLifePickupState).
void CollectExtraLife(ExtraLifePickup* pickup)
{
    CounterCaption* caption = &g_livesCaption;
    caption->vt->show(caption);
    GameProgress* save = g_saveData;
    if (save->lives < 99) {
        save->lives = save->lives + 1;
        caption->rate = 250.0f;
        caption->onDone = 0;
        caption->doneArg = 0;
    } else {
        save->lives = 99;
    }
}

// The extra life's state setter: at rest, a dropped one draws its life; collected, it starts the
// collect effect that ends in CollectExtraLife (or calls it when no effect is free), shows the lives
// counter, marks itself collected in the flag table, plays sound 0x69, tells its listener and is
// gone.
void SetExtraLifePickupState(ExtraLifePickup* self, s32 mode)
{
    if (self->state == mode) return;
    if (mode == PICKUP_STATE_IDLE) goto zero_case;
    if (mode == PICKUP_STATE_COLLECTED) goto one_case;
    goto call_tail;

zero_case:
    if (self->pooled != 0) {
        self->lifetimeLeft = RandomFloatInRange(self->lifetimeMin, self->lifetimeMax);
    }
    goto call_tail;

one_case:
    {
        Effect* c = CreateEffect(0x10, 0);
        if (c != 0) {
            c->p134 = self;
            c->params = (const T219C_Params*)g_extraLifeCollectEffectParams;
            c->vt->m00(c, &self->v140, 1.0f, 0);
            c->p20 = self;
            c->rotation[0] = self->m110.r[0];
            c->rotation[1] = self->m110.r[1];
            c->rotation[2] = self->m110.r[2];
        } else {
            CollectExtraLife(self);
        }
        g_livesCaption.vt->show(&g_livesCaption);
        SetFlagTableBit((FlagTable*)g_flagTable, self->collectedFlagIndex);
        StartSoundEffect(0x69, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        if (self->collectListener != 0) {
            ListenerMessage fr;
            fr.state = 1;
            fr.sender = self;
            self->collectListener->vtbl[31](self->collectListener, &fr);
        }
        mode = PICKUP_STATE_GONE;
    }

call_tail:
    SetPickupState(self, mode);
}

// Initialises a nitro: a pickup Sly on foot cannot collect.
void InitNitroPickup(NitroPickup* self)
{
    InitPickup(self);
    self->collectible = 0;
}

extern f32 D_00261BE4;

// A race vehicle (class 0x19) whose mesh touches the nitro takes it: the nitro is thrown along the
// vehicle's velocity (never downward), tells its listener, plays sound 0x2C and is gone, and the
// player's vehicle counts one more nitro (+0x858, at most 99) [inference: the Cooper Van races'
// nitros; Square spends one, world.cpp].
void UpdateNitroPickup(NitroPickup* self, f32 dt)
{
    typedef Vu0::Vec Vec;
    Vec4 probe;
    PlacedObject* found[6];
    u8 hit[0x30];
    Vec4 push;
    s32 n;

    UpdatePickup(self, dt);
    Vu0::Q(probe) = Vu0::Add(Vec::Of(self->v140), Vec::Of(g_nitroProbeOffset)).q;
    n = GatherObjectsById(self->world, 5, 0x19, 0, 6, found);
    for (s32 i = 0; i < n; i++) {
        f32 zero = 0.0f;
        PlacedObject* o = found[i];
        Vec d = Vu0::Sub(Vec::Of(o->v140), Vec::Of(probe));
        if (250000.0f < Vu0::ToFloat(Vu0::Dot(d, d))) {
            continue;
        }
        if (CollectMeshHits(&probe, 100.0f, ((Collider*)o)->tree.count2, (FaceRef*)(((Collider*)o)->tree.nodes), 0, &((Collider*)o)->meshCopy, 1, (MeshHitEntry*)hit) <= 0) {
            continue;
        }
        if ((void*)o == (void*)GetActiveSwitchedCollider()) {
            // the object's class is not known
            s32 c = *(s32*)((u8*)o + 0x858) + 1;
            s32 v = 99;
            if (c < 99) v = c;
            *(s32*)((u8*)o + 0x858) = v;
        }
        Vec k = Vec::ScalarAtValue(g_nitroPushScale);
        Vu0::Q(push) = Vu0::MulX(Vec::Of(o->v150), k).q;
        push.z = zero >? push.z;
        self->desc02()->m20(self, &push);
        if (self->collectListener != 0) {
            ListenerMessage msg;
            msg.state = 1;
            msg.sender = self;
            self->collectListener->vtbl[31](self->collectListener, &msg);
        }
        StartSoundEffect(0x2C, 0, 0, &self->v140, 7500.0f, 2500.0f, 2.0f, D_00261BE4, 0.0f, 0, 0);
        self->desc02()->m2F(self, PICKUP_STATE_GONE);
    }
}

