// SPDX-License-Identifier: CC0-1.0
// The file from 0x146100 to 0x149398 (its .rodata from 0x249E50, its .data from 0x2619A0):
// class 0x39's methods (0x146100 to 0x146340), then class 0x55 and the classes 0x56 to 0x5B
// derived from it, with their helpers: the pickups (include/pickup.h). Its name is ours, after
// them.
#include "common.h"
#include "assist_controller.h"
#include "globals.h"
#include "memory_card.h"
#include "game_clock.h"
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
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/memory_card.h"
#include "functions/placed_object.h"
#include "functions/pooled_object.h"
#include "functions/state_walker.h"
#include "functions/warp_menu.h"
#include "functions/world_contacts.h"
#include "functions/world.h"
#include "functions/switched_collider.h"

// What a pickup tells the world's object (World::keyedObjects[30], its slot 27) or its listener (slot
// 31): its state and itself.
struct StateMessage {
    s32 state;              // 0x00
    void* sender;           // 0x04
};

// The frame of a pickup's message handler (HandleCoinPickupNotification, HandleSprintHourglassNotification, HandleExtraLifePickupNotification): the
// message it sends, and the code GetStateWalkerCurrentKey gives it at 0x50.
struct NotifyFrame {
    StateMessage note;      // 0x00
    u8 pad08[0x50 - 0x08];
    s32 code;               // 0x50
    u8 pad54[0x60 - 0x54];
};

// The 0x50-byte message a pickup sends its listener's slot 31 (SetCoinPickupState, SetSprintHourglassState,
// SetExtraLifePickupState): the new state and the sender.
struct ListenerMessage {
    s32 state;              // 0x00
    void* sender;           // 0x04
    u8 pad08[0x40 - 0x08];
    s32 units;              // 0x40: the whole units counted so far (state 7)
    u8 pad44[0x50 - 0x44];
};

// g_coinCountCaption's rate (CounterCaption::rate) as a byte-packed field: CollectCoin's first
// store to it is unaligned in retail.
struct __attribute__((packed)) CaptionBoxView {
    u8 pad0[0x26C];
    f32 rate;
};

struct __attribute__((aligned(16))) PickupQuad {
    s32 a, b, c, d;
};

extern FlagTable g_flagTable;   // flagged_object.cpp defines it as two byte arrays: retail's two labels
extern s32 g_displayMode;
extern s32 g_timerCaptionState;
extern s32 g_memoryChecksumFailed;
extern void* g_sprintHourglass;
extern u8 g_timerCaptionActive[];

void ApplyScaledOffset(ScaledOffsetObject* self);
void AwardLuckyCharm(World* world);
void AddLife(void);
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* object, Vec4* position,
                   f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale, f32* interval, U64P* ambientDistance);
void CollectExtraLife(ExtraLifePickup* pickup);
s32 GatherFreePickups(World* self, s32 kind, s32 max, Pickup** out);
void CollectCoin(CoinPickup* coin);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
void RemoveLuckyCharmPickups(World* self);
Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);
void SortElements(void* base, u32 n, u32 size, s32 (*compare)(const void* x, const void* y));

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
// takes a Vec4): aligned to 16, which leaves the 8 bytes of zeros retail has after g_pickupGlintInterval.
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
void LoadScaledOffsetObject(ScaledOffsetObject* self, void* stream)
{
    LoadCollider(self, (BufferedStream*)stream);
    self->factorX = ReadBufferedFloat((BufferedStream*)stream);
    self->factorY = ReadBufferedFloat((BufferedStream*)stream);
}

// Starts the placed object and applies the offset.
void StartScaledOffsetObject(ScaledOffsetObject* self)
{
    StartPlacedObject(self);
    ApplyScaledOffset(self);
}

// Pushes one end of a contact out along the cross product of the object's second axis and the
// contact normal by the scale, normalised; does nothing when that vector is almost zero.
void ResolveScaledOffsetContact(ScaledOffsetObject* self, BodyContact* contact, s32 end)
{
    Vec4 push;
    Vu0::Q(push) = Vu0::Cross(Vu0::Q(self->worldRot.r[1]), Vu0::Q(contact->normal));
    f32 len = Vu0::ToFloat(Vu0::Length(Vu0::Q(push)));
    if (!(len < 0.0001f)) {
        Vec4 scale;
        Vec4* velocity = &contact->end[end].velocity;
        u128 cur = Vu0::Q(*velocity);
        Vu0::Q(scale) = Vu0::FromFloat(-(self->scale / len));
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(push), Vu0::Q(scale));
        Vu0::Q(*velocity) = Vu0::Sub(cur, Vu0::Q(push));
    }
}

// Sets the scale and, when it changed, clears the root's state bits, reapplies the offset and
// clears the root tries.
void SetOffsetScale(ScaledOffsetObject* self, f32 scale)
{
    if (scale != self->scale) {
        self->scale = scale;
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
            PlacedObjectElement* element = self->elems[i];
            element->x = -(self->scale * self->factorX);
            element->y = -(self->scale * self->factorY);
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
    s32 flagIndex = TakeFlagTableIndex(&g_flagTable);
    self->collectedFlagIndex = flagIndex;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_JUMP_ATTACK] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_DIVE] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_CANE] = OBJECT_EVENT_FLAG_STRIKE;
    self->eventFlagsByAttack[ATTACK_EVENT_SLOT_PROJECTILE] = OBJECT_EVENT_FLAG_STRIKE;
    self->collectible = 1;
}

// Marks the object, loads the placed object and resolves its links.
void LoadPickup(Pickup* self, void* stream)
{
    SetAimSpotEnabled(self, 1);
    LoadPlacedObject(self, stream);
    ResolveObjectLinks(self, 5, g_pickupLinks);
}

// Copies the placed object but keeps this pickup's own list link and collected flag index.
void CopyPickup(Pickup* self, void* other)
{
    s32 keep = self->collectedFlagIndex;
    u64 savedLink;
    __builtin_memcpy(&savedLink, self->tail374, 8);
    CopyPlacedObject(self, (PlacedObject*)other);
    __builtin_memcpy(self->tail374, &savedLink, 8);
    self->collectedFlagIndex = keep;
}

// Starts the placed object, finds and starts its class 0x75 object, and puts the pickup in its
// initial state, or gone when its flag-table bit says it was already collected (except in A
// Deadly Dance, level 0x308).
void StartPickup(Pickup* self)
{
    StartPlacedObject(self);
    void* joined = FindFirstObjectByIdGathered(self->world, 1, 0x75, self);
    self->joinedObject = (BaseObject*)joined;
    if (joined != 0) {
        ((void (*)(void*))((void**)*(void***)joined)[7])(joined);
    }
    GameProgress* progress = g_saveData;
    if (((progress->episodeIndex << 8) | progress->levelIndex) != 0x308) {
        if (TestFlagTableBit(&g_flagTable, self->collectedFlagIndex)) {
            self->initialState = PICKUP_STATE_GONE;
        }
    }
    self->desc02()->setState(self, self->initialState);
}

// The sources an object's animation gives (slot 0 of each): an offset or a frame, and a spin.
struct PickupSource;
struct PickupSourceVt { void (*get)(PickupSource* self, Pickup* owner, s32 z, void* a, Vec4* b, f32 t, f32 u); };
struct PickupSource { PickupSourceVt* vt; };
struct PickupSources { u8 pad0[4]; PickupSource* pos; PickupSource* rot; };
struct PickupAnimDesc { u8 pad0[0x9C]; PickupSources* sources; };
struct PickupAnim { u8 pad0[8]; PickupAnimDesc* desc; u8 pad0C[0x14 - 0x0C]; f32 time; f32 speed; };
struct PickupHost { u8 pad0[0x24]; PickupAnim* anim; };

// Whether two floats are within 0.0001 of each other.
static inline s32 IsNearlyEqual(f32 a, f32 b)
{
    return AreFloatsNearlyEqual(a, b, 0.0001f);
}

// A walk of a list with its frame pushed on g_activeListFrames for as long as it lives.
struct PickupListFrame {
    void* list;
    void* cursor;
    s32 linkOffset;
    PickupListFrame* prev;
    PickupListFrame(ObjectList* l)
    {
        list = l;
        cursor = l;
        linkOffset = l->offset;
        prev = (PickupListFrame*)g_activeListFrames;
        g_activeListFrames = (ListFrame*)this;
    }
    ~PickupListFrame() { g_activeListFrames = (ListFrame*)prev; }
};

// An object's placement set to the product a b of two rotations (MulRotation's rows): the
// object's own pointer is the one the rows are stored through.
static inline void SetRotationProduct(PlacedObject* object, const Mat3& a, const Mat3& b)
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
    object->rot = r;
}

// The same with a's rows loaded once as values and each row's two stores chained, as
// MulRotationRowsX (include/mul_rotation.h).
static inline void SetRotationProductRows(PlacedObject* object, const Mat3& a, const Mat3& b)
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
    object->rot = r;
}

// Moves the pickup for its state each frame (dt in seconds; quiet suppresses the sounds). An
// awarded lucky charm orbits the player (PICKUP_STATE_ORBITING), steering its angle toward the
// heading of the object it leads, then flies into him (PICKUP_STATE_ARRIVING); the other states
// move it by their own rules (see the cases).
void MovePickup(Pickup* self, f32 dt, s32 quiet)
{
    switch (self->state) {
    // An awarded charm: ease the orbit's angle, height and radius toward the orbit target, the
    // angle behind the object it follows taken the short way round; settled once there
    case PICKUP_STATE_ORBITING: {
        Vec4 v;
        Vec4 w;
        Mat3 m;
        Mat3 n;
        Mat3 p;
        SwitchedColliderData* lead = GetActiveSwitchedColliderData();
        v = *(Vec4*)g_pickupOrbitTarget;
        PlacedObject* reachObject = lead->pickupReachObject;
        f32 targetAngle = WrapAngle(ArctangentOfRatio(reachObject->worldRot.r[0].y, reachObject->worldRot.r[0].x)) + 15.707964f;
        v.x = targetAngle;
        f32 gap = targetAngle - self->motionPos.x;
        if (__builtin_fabsf(gap + 6.2831855f) < __builtin_fabsf(gap)) {
            v.x = targetAngle + 6.2831855f;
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
        // On the orbit around the charm anchor, facing it, the spin rolled out
        ComputePolarOffset((Vec3*)&w, self->motionPos.x, self->motionPos.y, self->motionPos.z);
        *(Vu0::Vec*)&self->pos = Vu0::Add(Vu0::Vec::Of(lead->charmAnchor->worldPos), Vu0::Vec::Of(w));
        self->velocity = g_zeroVector;
        Vu0::Q(w) = Vu0::Sub(Vu0::Q(lead->charmAnchor->worldPos), Vu0::Q(self->pos));
        w.z *= g_pickupAimZScale;
        BuildBasisFromX(&w, &m);
        BuildAxisAngleMatrix(&g_unitXVector, -2.5f, (Mat3*)&n);
        MulRotation(&m, m, n);
        f32 t = ApproachAngleWithRamp(self->spinAngle, 0.0f, dt, g_pickupRollRamp, 0);
        self->spinAngle = t;
        BuildAxisAngleMatrix((const Vec4*)&self->spinAxis.x, t, (Mat3*)&p);
        SetRotationProduct(self, p, m);
        break;
    }
    // Arriving: move and turn a fraction of the way toward the charm display's frame as it will
    // be when the arrival time is up
    case PICKUP_STATE_ARRIVING: {
        Vec4 v;
        Vec4 w;
        Mat3 m;
        Mat3 n;
        Mat3* rot = &self->rot;
        SwitchedColliderData* lead = GetActiveSwitchedColliderData();
        f32 t = self->stateSince + g_pickupArriveTime - g_gameTime;
        ComputeObjectFrameAtTime(lead->charmDisplays[1], 0, t, &v, &m, 0, 0);
        MultiplyMatrices3x3(rot, &m, &n);
        f32 angle;
        MatrixToAxisAngle(&n, &angle, (Vec4*)&w.x);
        f32 fraction = dt / (t >? dt);
        BuildAxisAngleMatrix((const Vec4*)&w.x, angle * fraction, (Mat3*)&n);
        SetRotationProductRows(self, n, *rot);
        Vu0::Q(self->pos) = Vu0::MulXSum(Vu0::Q(v), Vu0::Scalar(fraction), Vu0::Q(self->pos), Vu0::Scalar(1.0f - fraction));
        break;
    }
    // Pulled by the cane: close in on its tip as it will be when the cane move ends
    case PICKUP_STATE_PULLED: {
        Vec4 v;
        f32 t = g_player->caneModeEndTime - g_gameTime;
        t = t >? 0.0f;
        f32 fraction = dt / (t + dt);
        ComputeObjectFrameAtTime((PlacedObject*)g_player->caneTip, 0, t, &v, 0, 0, 0);
        Vu0::Q(self->pos) = Vu0::MulXSum(Vu0::Q(v), Vu0::Scalar(fraction), Vu0::Q(self->pos), Vu0::Scalar(1.0f - fraction));
        break;
    }
    // Free motion, with drag at rest and while vanishing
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
        Vu0::Q(self->velocity) = Vu0::Q(self->motionVel);
        break;
    }
    }
    // The host's animation adds an offset and a turn, in a frame facing the camera
    PickupHost* host = (PickupHost*)self->host;
    if (host != 0 && host->anim != 0 && host->anim->desc->sources != 0) {
        Vec4 v;
        Vec4 off;
        Vec4 spin;
        Vec4 turn;
        Mat3 face;
        Mat3 r;
        Vu0::Q(v) = Vu0::Sub(Vu0::Q(g_camera->position), Vu0::Q(self->pos));
        v.z = 0.0f;
        BuildBasisFromXAndZHint(&v, (Vec4*)&g_unitZVector, &face);
        PickupAnim* anim = ((PickupHost*)self->host)->anim;
        PickupSource* src = anim->desc->sources->pos;
        if (src != 0) {
            src->vt->get(src, self, 0, &off, &spin, anim->time, anim->speed);
            Vu0::Q(self->pos) = Vu0::Add(Vu0::Q(self->pos), Vu0::Rotate(face, Vu0::Q(off)));
            Vu0::Q(self->velocity) = Vu0::Add(Vu0::Q(self->velocity), Vu0::Rotate(face, Vu0::Q(spin)));
        }
        anim = ((PickupHost*)self->host)->anim;
        src = anim->desc->sources->rot;
        if (src != 0) {
            src->vt->get(src, self, 0, &r, &turn, anim->time, anim->speed);
            SetRotationProduct(self, face, r);
            Vu0::Q(self->angularVelocity) = Vu0::Rotate(face, Vu0::Q(turn));
        }
    }
    // Move the children with it, and recompute its frame unless quiet
    PickupListFrame frame(&self->children);
    PlacedObject* head = *(PlacedObject**)frame.list;
    frame.cursor = (u8*)head + frame.linkOffset;
    PlacedObject* c = head;
    if (c != 0) {
        do {
            if (c->desc->flags & 1) {
                c->desc->move(c, dt, 1);
            }
            PlacedObject* next = *(PlacedObject**)frame.cursor;
            frame.cursor = (u8*)next + frame.linkOffset;
            c = next;
        } while (c != 0);
    }
    if (quiet == 0) {
        void (*fn)(BaseObject*) = self->desc->recomputeFrame;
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
    if (self->colliderFlags & bit) {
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
    Vec4 normal;            // 0x10
    f32 depth;              // 0x20
    u8 pad24[0x30 - 0x24];
};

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
    Vu0::Q(lo) = Vu0::MulAddX(Vec::Of(self->worldPos), Vec::Of(g_unitScale), Vec::Scalar(-self->collisionRadius)).q;
    Vu0::Q(hi) = Vu0::MulAddX(Vec::Of(self->worldPos), Vec::Of(g_unitScale), Vec::Scalar(self->collisionRadius)).q;
    Vec4 dir;
    Vec4 bestN;
    PickupMeshHit hits[8];
    s32 count;
    Collider** list;
    // The deepest overlap the pickup moves into: a sphere collider (flag 0x10000000000) by its
    // distance, any other by its mesh's triangle hits
    GatherCollidersInBox(self->world, 0, &lo, &hi, IsPickupBounceSurface, self, &count, &list);
    for (s32 i = 0; i < count; i++) {
        Collider* collider = list[i];
        if (collider->colliderFlags & 0x10000000000ULL) {
            f32 dist = Vu0::Distance(collider->worldPos, self->worldPos) - collider->sphereRadius - self->collisionRadius;
            if (dist < best) {
                Vu0::Set(dir, Vu0::NormalizeOr(Vu0::Sub(Vec::Of(self->motionPos), Vec::Of(collider->worldPos)),
                                               Vec::Of(g_unitXVector)).q);
                if (Vu0::ToFloat(Vu0::Dot(Vec::Of(self->motionVel), Vec::Of(dir))) < 0.0f) {
                    best = dist;
                    bestN = dir;
                }
            }
        } else if (collider->tree.nodes != 0) {
            s32 hitCount = CollectMeshHits(&self->worldPos, self->collisionRadius, collider->tree.count, (FaceRef*)collider->tree.nodes, 0, &collider->meshCopy, 8, (MeshHitEntry*)hits);
            for (s32 j = 0; j < hitCount; j++) {
                PickupMeshHit* hit = &hits[j];
                f32 depth = hit->depth;
                if (depth < best && Vu0::ToFloat(Vu0::Dot(Vec::Of(self->motionVel), Vec::Of(hit->normal))) < 0.0f) {
                    bestN = hit->normal;
                    best = depth;
                }
            }
        }
    }
    f32 zero = 0.0f;
    // A floor under a falling pickup bounces the vertical speed and slides the rest; the first
    // bounce too weak is raised to the minimum and marks it landed. Any other surface bounces it
    // along the normal. Then it is pushed out of the surface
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

// Collects a collectible pickup that Sly reaches: within the player's own reach, or, for a coin while
// the saved world bit 0x20 is set, coming toward him within g_pickupTouchRadius (the Coin Magnet
// page [inference: the bit is the page's]), or when his mesh touches it.
void CollectPickupNearPlayer(Pickup* self)
{
    Vec4 hit[3];
    Vec4 reachVelocity;
    Vec4 ownVelocity;
    if (self->collectible != 0) {
        SwitchedColliderData* data = GetActiveSwitchedColliderData();
        if (data->pickupReachActive != 0 && data->pickupReachObject != 0) {
            Vec4* pos = &self->worldPos;
            f32 radius = g_pickupTouchRadius;
            u128 diff = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(data->pickupReachObject->worldPos));
            f32 distSq = Vu0::ToFloatMoved(Vu0::Dot(diff, diff));
            // Within the touch radius of the object that collects
            if (!(radius * radius < distSq)) {
                f32 reach = data->pickupReachRadius;
                if (distSq < reach * reach) {
                    self->desc02()->setState(self, PICKUP_STATE_COLLECTED);
                    return;
                }
                // The Coin Magnet takes a coin not moving away from it fast
                if ((GetUsableVaultRewards() & VAULT_REWARD_COIN_MAGNET) != 0 && IsObjectOfKind(self, PICKUP_CLASS_COIN) != 0) {
                    ComputeObjectMotionInFrame(data->pickupReachObject, 0, &data->pickupReachObject->worldPos, &reachVelocity, 0, 0, 0);
                    ComputeObjectMotionInFrame(self, 0, pos, &ownVelocity, 0, 0, 0);
                    u128 offset = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(data->pickupReachObject->worldPos));
                    u128 fallback = *(const u128*)&g_zeroVector;
                    u128 rel = Vu0::Sub(Vu0::Q(ownVelocity), Vu0::Q(reachVelocity));
                    u128 dir = Vu0::NormalizeOrMoved(offset, fallback);
                    if (-50.0f < Vu0::ToFloat(Vu0::Dot(rel, dir))) {
                        self->desc02()->setState(self, PICKUP_STATE_COLLECTED);
                        return;
                    }
                }
                // Or that object's mesh touches it
                PlacedObject* reachObject = data->pickupReachObject;
                if ((reachObject->desc->flags & 2) != 0 && ((Collider*)reachObject)->tree.nodes != 0) {
                    if (CollectMeshHits(pos, self->touchRadius, ((Collider*)reachObject)->tree.count, (FaceRef*)(((Collider*)reachObject)->tree.nodes), 0, &((Collider*)reachObject)->meshCopy, 1, (MeshHitEntry*)hit) != 0) {
                        self->desc02()->setState(self, PICKUP_STATE_COLLECTED);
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
            self->desc02()->setState(self, PICKUP_STATE_COLLECTED);
        }
    }
    return 1;
}

// Per-frame update of a pickup: updates the placed object and moves it, and does what its state
// asks (see the cases). As its face turns past the camera's plane it may (by glintChance, at most
// once per g_pickupGlintInterval) start an effect at the anchor on the side the camera faces.
void UpdatePickup(Pickup* self, f32 dt)
{
    s32 below = 1;
    Vec4 facing;
    UpdatePlacedObject(self, dt);
    // A glint as the pickup's face turns past the camera
    TransformDirectionBetweenFrames(self, 0, &g_pickupFacingDirection, &facing);
    if (!(Vu0::ToFloat(Vu0::Dot(Vu0::Q(facing), Vu0::Q(*(Vec4*)g_camera->rotationRow1))) < 0.0f)) {
        below = 0;
    }
    if (below != self->belowCameraPlane) {
        if (RandomFloatInRange(0.0f, 1.0f) < self->glintChance && g_pickupGlintInterval < g_gameClock.time - self->lastGlintTime) {
            PlacedObject* at;
            if (Vu0::ToFloat(Vu0::Dot(Vu0::Q(facing), Vu0::Q(*(Vec4*)g_camera->rotation))) < 0.0f) {
                at = self->glintAnchorAway;
            } else {
                at = self->glintAnchorToward;
            }
            if (at != 0) {
                Effect* effect = CreateEffect(0x19, 0);
                if (effect != 0) {
                    f32 one = 1.0f;
                    self->lastGlintTime = g_gameClock.time;
                    ((void (*)(Effect*, void*, s32, f32))effect->vt->init)(effect, (u8*)&at->pendingStartLink, 0, one);
                    effect->host = self;
                    effect->life = 1.5f / (one >? __builtin_fabsf(self->angularVelocity.z));
                }
            }
        }
        self->belowCameraPlane = below;
    }
    // While pulled, the count accumulates at countRate and goes to the listener in whole units
    // (message 0x81)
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
    // At rest: bounce while moving fast, and wait for the player
    case PICKUP_STATE_IDLE:
        if (10000.0f < Vu0::ToFloat(Vu0::Dot(Vu0::Q(self->motionVel), Vu0::Q(self->motionVel)))) {
            BouncePickupOffSurfaces(self);
        }
        CollectPickupNearPlayer(self);
        break;
    // Falling: gone after a timeout, at rest once landed and slow; after a second its joined
    // object goes back into the world and it can be collected
    case PICKUP_STATE_FALLING:
        if (g_pickupFallTimeout < g_gameClock.time - self->stateSince) {
            self->desc02()->setState(self, PICKUP_STATE_GONE);
            break;
        }
        if (self->landed != 0 && self->motionVel.z < 25.0f) {
            self->landed = 0;
            self->desc02()->setState(self, PICKUP_STATE_IDLE);
            break;
        }
        BouncePickupOffSurfaces(self);
        if (!(1.0f < g_gameClock.time - self->stateSince)) {
            break;
        }
        self->joinedObject->desc->addToParent(self->joinedObject);
    case PICKUP_STATE_VANISHING:
        CollectPickupNearPlayer(self);
        break;
    // An awarded charm: falls when the reach ends, arrives once settled
    case PICKUP_STATE_ORBITING:
        if (GetActiveSwitchedColliderData()->pickupReachActive == 0) {
            self->desc02()->setState(self, PICKUP_STATE_FALLING);
        } else if (self->orbitSettled != 0) {
            self->desc02()->setState(self, PICKUP_STATE_ARRIVING);
        }
        break;
    // Counted once it has arrived if Sly has room for it, else pushed off to fall
    case PICKUP_STATE_ARRIVING: {
        SwitchedColliderData* active = GetActiveSwitchedColliderData();
        if (active->pickupReachActive != 0) {
            GameProgress* progress = g_saveData;
            if (progress->luckyCharms < GetMaxLuckyCharms()) {
                goto charmArrives;
            }
        }
        {
            PlacedObject* reachObject = active->pickupReachObject;
            Vec4 pushVelocity;
            Vu0::Q(pushVelocity) = Vu0::Add(Vu0::Vec::Of(reachObject->velocity), Vu0::Rotate(reachObject->rot, Vu0::Vec::Of(g_charmPushOffOffset))).q;
            self->desc02()->setVelocity(self, &pushVelocity);
            self->desc02()->setState(self, PICKUP_STATE_FALLING);
        }
        break;
    charmArrives:
        if (g_pickupArriveTime < g_gameTime - self->stateSince) {
            g_saveData->luckyCharms++;
            self->desc02()->setState(self, PICKUP_STATE_GONE);
            RemoveLuckyCharmPickups(g_currentWorld);
        }
        break;
    }
    // Collected when the cane move ends
    case PICKUP_STATE_PULLED:
        if (g_player->caneModeEndTime <= g_gameTime) {
            self->desc02()->setState(self, PICKUP_STATE_COLLECTED);
        }
        break;
    }
    ClearRootTries(self);
}

// Draw hook that scales an awarded lucky charm: while orbiting the scale grows (over
// g_pickupGrowTime seconds from the state's start) or shrinks and is applied to the draw
// transform; does nothing for objects flagged hidden (bit 32). States 4 and 5 scale the drawn
// object by a curve of the time in the state: each arm evaluates it and splats it itself, so
// cross-jumping leaves only the arms' own loads in them.
void ApplyPickupScale(Pickup* self, void* camera, void* transform)
{
    if (self->flags & (1ULL << 32)) return;
    s32 state = self->state;
    switch (state) {
    case PICKUP_STATE_ORBITING:
    case PICKUP_STATE_ARRIVING: {
        DrawTransform scaled;
        Quad16 scale;
        Mat4A scaleMatrix;
        f32 factor;
        if (state == PICKUP_STATE_ORBITING) {
            f32 progress = (g_gameTime - self->stateSince) / g_pickupGrowTime;
            f32 lo = 0.0f;
            f32 hi = 1.0f;
            f32 x;
            if (progress < lo) x = lo;
            else if (hi < progress) x = hi;
            else x = progress;
            f32* curve = g_pickupGrowScaleCurve;
            factor = curve[0];
            factor += x * (curve[1] + x * curve[2]);
            Vu0::Q(scale) = Vu0::Splat(factor);
            } else {
            f32 progress = (g_gameTime - self->stateSince) / g_pickupArriveTime;
            f32 lo = 0.0f;
            f32 hi = 1.0f;
            f32 x;
            if (progress < lo) x = lo;
            else if (hi < progress) x = hi;
            else x = progress;
            f32* curve = g_pickupArriveScaleCurve;
            factor = curve[0];
            factor += x * (curve[1] + x * curve[2]);
            Vu0::Q(scale) = Vu0::Splat(factor);
            }
        BuildScaledTransformMatrix((f32*)&g_zeroVector, (f32 (*)[4])&g_identityMatrix, (f32*)&scale, (f32 (*)[4])&scaleMatrix);
        BuildPlacedObjectTransform(self, (Quad16*)transform, (ScaledTransform*)&scaled);
        *(Mat4A*)&scaled = MultiplyMatrices(*(Mat4A*)&scaled, scaleMatrix);
        transform = &scaled;
        break;
    }
    }
    ApplyPlacedObjectTransform(self, (Camera*)camera, (ScaledTransform*)transform);
}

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
    SwitchedColliderData* active = GetActiveSwitchedColliderData();
    // Outside rest and vanishing, the pickup moves in the world's frame
    if (state != PICKUP_STATE_IDLE && state != PICKUP_STATE_VANISHING) {
        self->desc->reparent(self, 0);
    }
    // Leaving a state without motion of its own: take up the object's position and velocity
    switch (self->state) {
    case PICKUP_STATE_NONE:
    case PICKUP_STATE_GONE:
    case PICKUP_STATE_ORBITING:
    case PICKUP_STATE_ARRIVING:
        self->motionPos = self->pos;
        self->motionVel = self->velocity;
        break;
    default:
        break;
    }
    if ((u32)state < 8) {
        // The new state's motion and the state walker's key
        switch (state) {
        case PICKUP_STATE_IDLE: {
            s32 saved = self->idleEvent;
            self->motionAccel = g_zeroVector;
            event = 0x261;
            if (saved != -1) {
                event = saved;
            }
            break;
        }
        case PICKUP_STATE_PULLED:
            event = 0x262;
            self->motionAccel = g_zeroVector;
            break;
        case PICKUP_STATE_FALLING:
            event = 0x260;
            self->motionAccel = *(Vec4*)g_pickupFallAcceleration;
            break;
        // Back to the pool when dropped, and out of the world
        case PICKUP_STATE_GONE:
            if (self->notPooled == 0) {
                self->pooled = (void*)1;
            }
            self->desc->removeFromParent(self);
            break;
        // The orbit starts where it is, in cylindrical terms around the charm anchor, with the
        // turn still to make toward facing the anchor
        case PICKUP_STATE_ORBITING: {
            Vec4 dir;
            Mat3 basis;
            Mat3 turned;
            ConvertOffsetToCylindrical(&self->worldPos, &active->charmAnchor->worldPos, &self->motionPos.x, &self->motionPos.y, &self->motionPos.z);
            self->motionVel = *(Vec4*)g_awardedCharmStartVelocity;
            self->motionAccel = g_zeroVector;
            Vu0::Q(dir) = Vu0::Sub(Vu0::Q(active->charmAnchor->worldPos), Vu0::Q(self->worldPos));
            dir.z = dir.z * g_pickupAimZScale;
            BuildBasisFromX(&dir, &basis);
            BuildAxisAngleMatrix(&g_unitXVector, -2.5f, (Mat3*)&turned);
            MulRotationRowsX(&basis, basis, turned);
            MultiplyMatrices3x3(&basis, &self->worldRot, &turned);
            MatrixToAxisAngle(&turned, &self->spinAngle, &self->spinAxis);
            self->orbitSettled = 0;
            break;
        }
        // The flight in starts from the offset to the anchor
        case PICKUP_STATE_ARRIVING:
            Vu0::Q(self->motionPos) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(active->charmAnchor->worldPos));
            self->motionVel = self->motionAccel = g_zeroVector;
            break;
        case PICKUP_STATE_VANISHING:
            event = 0x263;
            self->motionAccel = g_zeroVector;
            break;
        default:
            break;
        }
    }
    // The joined object is in the world only at rest and while vanishing
    if (state == PICKUP_STATE_IDLE || state == PICKUP_STATE_VANISHING) {
        BaseObject* obj = self->joinedObject;
        if (obj != 0) {
            obj->desc->addToParent(obj);
        } else {
            obj->desc->removeFromParent(0);
        }
    } else {
        BaseObject* obj = self->joinedObject;
        if (obj != 0) {
            obj->desc->removeFromParent(obj);
        }
    }
    // stored through the field's address, which flags the store neither as a member nor as a
    // scalar: a member store is scheduled after the clock's load (docs/toolchain/alias-classes.md)
    *&self->state = state;
    self->stateSince = g_gameTime;
    // A key starts the state walker or moves it on; no key destroys it
    if (event != -1) {
        void* walker = self->host;
        if (walker == 0) {
            void* made = CreateStateWalker((StateGraph*)(self->stateGraph), self, event, 0);
            self->host = made;
            if (0.0f < self->walkerTimeOffset) {
                AdvanceStateWalkerTime((StateWalker*)made, self->walkerTimeOffset);
            }
        } else {
            SetStateWalkerTarget((StateWalker*)walker, event);
        }
    } else {
        void* walker = self->host;
        if (walker != 0) {
            DestroyStateWalker((StateWalker*)walker);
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
    self->desc02()->setState(self, PICKUP_STATE_GONE);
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
    BaseObject* obj = self->world->keyedObjects[30];
    if (obj != 0) {
        fr.note.state = 1;
        fr.note.sender = self;
        obj->desc->receiveMessage(obj, &fr.note);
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
        self->desc02()->setState(self, PICKUP_STATE_VANISHING);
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
        charm->desc->addToParent(charm);
        charm->desc->reparent(charm, 0);
        UnprojectCameraPoint(g_camera, g_awardedCharmScreenPoint, (Vec4*)launchPoint);
        charm->desc02()->setPosition(charm, (Vec4*)launchPoint);
        charm->desc02()->setRotation(charm, (Mat3*)&g_identityMatrix);
        charm->desc02()->setVelocity(charm, (Vec4*)&g_zeroVector);
        charm->desc02()->setSpin(charm, (Vec4*)&g_zeroVector);
        charm->desc02()->setState(charm, PICKUP_STATE_ORBITING);
        *(PickupQuad*)&charm->motionVel = g_awardedCharmVelocity;
        QueryValueListMask((ValueListObject*)world->valueListObject, charm->boundRadius, (u128*)&charm->worldPos, &charm->visibilityMask);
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
    CoinPickup* coin = self;
    if (coin->state != mode) {
        switch (mode) {
        // A dropped coin draws its life
        case PICKUP_STATE_IDLE:
            if (coin->pooled != 0) {
                coin->lifetimeLeft = RandomFloatInRange(coin->lifetimeMin, coin->lifetimeMax);
            }
            break;
        // Collected: the collect effect ends in CollectCoin
        case PICKUP_STATE_COLLECTED:
                Effect* effect = CreateEffect(0x10, 0);
                if (effect != 0) {
                    effect->params = (const T219C_Params*)g_coinCollectEffectParams;
                    effect->source = self;
                    effect->vt->init(effect, &coin->worldPos, 1.0f, 0);
                    effect->object = self;
                    effect->rotation[0] = coin->worldRot.r[0];
                    effect->rotation[1] = coin->worldRot.r[1];
                    effect->rotation[2] = coin->worldRot.r[2];
                } else {
                    CollectCoin(self);
                }
                g_coinCountCaption.vt->show(&g_coinCountCaption);
                f32 zero = 0.0f;
                StartSoundEffect(0x78, 0, 0, 0, 3000.0f, 300.0f, 1.0f, zero, zero, 0, 0);
                if (coin->collectListener != 0) {
                    ListenerMessage msg;
                    msg.state = 1;
                    msg.sender = self;
                    coin->collectListener->vtbl[31](coin->collectListener, &msg);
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
    LuckyCharmPickup* charm = self;
    InitPickup(charm);
    f32 radius = 60.0f;
    f32 k300 = 300.0f;
    f32 slideRetention = 0.75f;
    f32 bounceRetention = 0.5f;
    f32 glintChance = 0.35f;
    charm->glintChance = glintChance;
    charm->f344 = k300;
    charm->slideRetention = slideRetention;
    charm->bounceRetention = bounceRetention;
    charm->collisionRadius = radius;
    charm->i348 = 0;
    charm->touchRadius = radius;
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
    TreasureKey* key = self;
    InitPickup(key);
    f32 radius = 35.0f;
    f32 retention = 0.6f;
    f32 k500 = 500.0f;
    f32 minBounceSpeed = 250.0f;
    f32 glintChance = 0.75f;
    LevelRecord* level = g_currentLevel;
    key->touchRadius = key->collisionRadius = radius;
    key->f344 = k500;
    key->minBounceSpeed = minBounceSpeed;
    key->bounceRetention = key->slideRetention = retention;
    key->glintChance = glintChance;
    if (level->flags & 2) {
        key->initialState = PICKUP_STATE_GONE;
    }
}

// The treasure key's state setter: collected, it records the level's key and counts it in the
// episode (once; not when the running code checksum failed, g_memoryChecksumFailed), shows the key counter,
// tells the player (slot 78, startEffect), sends script event 2, resets the assist level and extra-life meter and saves the game.
void SetTreasureKeyState(TreasureKey* self, s32 state)
{
    if (self->state == state) return;
    if (state == PICKUP_STATE_COLLECTED) {
        LevelRecord* level = g_currentLevel;
        s32 bits = level->flags;
        if ((bits & 2) == 0) {
            EpisodeRecord* episode = g_currentEpisode;
            level->flags = bits | 2;
            s32 checksumFailed = g_memoryChecksumFailed; s32 old = episode->keysFound; episode->keysFound = old + 1; if (checksumFailed != 0) episode->keysFound = old;
        }
        g_keyCountCaption.vt->show(&g_keyCountCaption);
        SwitchedCollider* player = (SwitchedCollider*)GetActiveSwitchedCollider();
        if (player != 0) {
            player->desc05()->startEffect(player, 0, self);
        }
        TriggerScriptEvent(self, 2, 0, 0);
        state = PICKUP_STATE_GONE;
        ResetAssist(&g_assistController);
        StartMemoryCardSave(&g_memoryCard);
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
    self->desc02()->setState(self, PICKUP_STATE_GONE);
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
    BaseObject* dev = self->world->keyedObjects[30];
    if (dev != 0) {
        fr.note.state = 1;
        fr.note.sender = self;
        dev->desc->receiveMessage(dev, &fr.note);
    }
    AppendQueuedCall(self->world, (void*)FinishSprintHourglassVanish, self, 0, 0);
}

// Updates the hourglass; at rest it starts vanishing once the game clock reaches the world's
// deadlineTime.
void UpdateSprintHourglass(SprintHourglass* self, f32 dt)
{
    UpdatePickup(self, dt);
    if (self->state != PICKUP_STATE_IDLE) return;
    if (self->world->deadlineTime <= g_gameTime) self->desc02()->setState(self, PICKUP_STATE_VANISHING);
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
struct PickupCandidate {
    union {
        f32 dist;
        u32 bits;
    };
    Pickup* obj;
};

// Fills out with up to max pickups of class kind from the pool of dropped ones (Pickup::pooled):
// gone ones first, then the farthest from the viewer (the player, or else the camera), so a pickup
// still in view is reused last. Returns how many.
s32 GatherFreePickups(World* self, s32 kind, s32 max, Pickup** out)
{
    Vec4 origin;
    PickupCandidate* recs;
    s32 n;
    if (max == 0) {
        return 0;
    }
    PushBackMemoryMark();
    SwitchedCollider* viewer = (SwitchedCollider*)GetActiveSwitchedCollider();
    Vec4* src;
    if (viewer != 0) {
        src = &viewer->worldPos;
    } else {
        src = (Vec4*)g_camera->position;
    }
    origin = *src;
    // Each dropped pickup of the class, by its squared distance from the viewer, gone ones as far
    // as can be
    n = 0;
    recs = (PickupCandidate*)AllocateBackMemory(CountListItems(&self->pickupList) * 8);
    for (Pickup* pickup = (Pickup*)self->pickupList.head; pickup != 0; pickup = pickup->nextPickup) {
        if (pickup->pooled != 0 && ((BaseObjectDescriptor*)pickup->desc)->id == kind) {
            PickupCandidate* candidate = &recs[n++];
            candidate->obj = pickup;
            if (pickup->state == PICKUP_STATE_GONE) {
                candidate->dist = 3.4028234663852886e+38f;
            } else {
                u128 offset = Vu0::Sub(Vu0::Q(origin), Vu0::Q(pickup->worldPos));
                candidate->bits = Vu0::ToBits(Vu0::Dot(offset, offset));
            }
        }
    }
    // Farthest first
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
        out = (Pickup**)AllocateBackMemory(n * 4);
    }
    count = GatherFreePickups(self, kind, n, out);
    i = 0;
    step = 6.2831855f / (f32)n;
    ang = RandomFloatInRange(0.0f, 6.2831855f);
    // Each into the world at the point, falling outward at the next angle round the circle, its
    // walker a little behind the last one's
    {
        for (; i < count;) {
            Pickup* pickup = out[i];
            u8* motionVel = (u8*)&pickup->motionVel;
            f32 speed;
            f32 lift;
            pickup->desc->addToParent(pickup);
            pickup->desc->reparent(pickup, 0);
            pickup->desc02()->setPosition(pickup, point);
            pickup->desc02()->setRotation(pickup, (Mat3*)&g_identityMatrix);
            pickup->desc02()->setVelocity(pickup, (Vec4*)&g_zeroVector);
            pickup->desc02()->setSpin(pickup, (Vec4*)&g_zeroVector);
            pickup->walkerTimeOffset = (f32)i * g_scatterStagger;
            pickup->landed = 0;
            i++;
            pickup->desc02()->setState(pickup, PICKUP_STATE_FALLING);
            speed = RandomFloatInRange(g_scatterSpeedRange[0], g_scatterSpeedRange[1]);
            lift = RandomFloatInRange(g_scatterLiftRange[0], g_scatterLiftRange[1]);
            ComputePolarOffset((Vec3*)motionVel, ang, speed, lift);
            ang += step;
            QueryValueListMask((ValueListObject*)self->valueListObject, pickup->boundRadius, (u128*)&pickup->worldPos, &pickup->visibilityMask);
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
            pickup->desc02()->setState(pickup, PICKUP_STATE_GONE);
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
    self->desc02()->setState(self, PICKUP_STATE_GONE);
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
    BaseObject* dev = self->world->keyedObjects[30];
    if (dev != 0) {
        fr.note.state = 1;
        fr.note.sender = self;
        dev->desc->receiveMessage(dev, &fr.note);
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
        self->desc02()->setState(self, PICKUP_STATE_VANISHING);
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

// A dropped life draws its life
zero_case:
    if (self->pooled != 0) {
        self->lifetimeLeft = RandomFloatInRange(self->lifetimeMin, self->lifetimeMax);
    }
    goto call_tail;

// Collected: the collect effect ends in CollectExtraLife
one_case:
    {
        Effect* effect = CreateEffect(0x10, 0);
        if (effect != 0) {
            effect->source = self;
            effect->params = (const T219C_Params*)g_extraLifeCollectEffectParams;
            effect->vt->init(effect, &self->worldPos, 1.0f, 0);
            effect->object = self;
            effect->rotation[0] = self->worldRot.r[0];
            effect->rotation[1] = self->worldRot.r[1];
            effect->rotation[2] = self->worldRot.r[2];
        } else {
            CollectExtraLife(self);
        }
        g_livesCaption.vt->show(&g_livesCaption);
        SetFlagTableBit(&g_flagTable, self->collectedFlagIndex);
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

// A race vehicle (class 0x19) whose mesh touches the nitro takes it: the nitro is thrown along the
// vehicle's velocity (never downward), tells its listener, plays sound 0x2C and is gone, and the
// player's vehicle counts one more nitro (PathFollower::nitros, at most 99) [inference: the Cooper Van races'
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
    Vu0::Q(probe) = Vu0::Add(Vec::Of(self->worldPos), Vec::Of(g_nitroProbeOffset)).q;
    // Each race vehicle near the nitro whose mesh touches it takes it
    n = GatherObjectsById(self->world, 5, 0x19, 0, 6, found);
    for (s32 i = 0; i < n; i++) {
        f32 zero = 0.0f;
        PathFollower* vehicle = (PathFollower*)found[i];
        Vec offset = Vu0::Sub(Vec::Of(vehicle->worldPos), Vec::Of(probe));
        if (250000.0f < Vu0::ToFloat(Vu0::Dot(offset, offset))) {
            continue;
        }
        if (CollectMeshHits(&probe, 100.0f, vehicle->tree.count2, (FaceRef*)vehicle->tree.nodes, 0, &vehicle->meshCopy, 1, (MeshHitEntry*)hit) <= 0) {
            continue;
        }
        // The player's vehicle counts one more
        if ((void*)vehicle == (void*)GetActiveSwitchedCollider()) {
            s32 count = vehicle->nitros + 1;
            s32 clamped = 99;
            if (count < 99) clamped = count;
            vehicle->nitros = clamped;
        }
        // The nitro is thrown along the vehicle's motion, never downward, and is gone
        Vec pushScale = Vec::ScalarAtValue(g_nitroPushScale);
        Vu0::Q(push) = Vu0::MulX(Vec::Of(vehicle->velocity), pushScale).q;
        push.z = zero >? push.z;
        self->desc02()->setVelocity(self, &push);
        if (self->collectListener != 0) {
            ListenerMessage msg;
            msg.state = 1;
            msg.sender = self;
            self->collectListener->vtbl[31](self->collectListener, &msg);
        }
        StartSoundEffect(0x2C, 0, 0, &self->worldPos, 7500.0f, 2500.0f, 2.0f, D_00261BE4, 0.0f, 0, 0);
        self->desc02()->setState(self, PICKUP_STATE_GONE);
    }
}
