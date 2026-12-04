// SPDX-License-Identifier: CC0-1.0
// From 0x1D62E0 to 0x1D8E40: classes 0x07 and 0x3F, the output buffer and the first of class
// 0x19's functions. Its .data runs from 0x275140 to 0x2754FC; its .rodata is the "%s" of
// func_001D72C8 and the float of func_001D8470 (0x24DC90 to 0x24DC98). Its start is an edge retail
// proves. Its end is a choice: the cut before path_follower_helpers.cpp, made on loop.c's threshold (that
// file's head), which no boundary signal shows. Between the two it could still be several files.
// Its name is ours, after its largest family, the path follower's start and steps (class 0x19),
// whose other functions follow in path_follower_helpers.cpp and world.cpp.
#include "common.h"
#include "hit_kind.h"
#include "player_state.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "pad_record.h"
#include "deferred_request.h"
#include "list_iter.h"
#include "switched_collider.h"
#include "state_trigger.h"
#include "child_group_object.h"
#include "screen_element.h"
#include "object_link.h"
#include "object_message.h"
#include "hit_request.h"
#include "output_buffer.h"
#include "shapes.h"
#include "globals.h"
#include "world.h"
#include "queued_call.h"
#include "effect.h"
#include "game_progress.h"
#include "buffered_stream.h"
#include "value_range.h"
#include "script_value.h"
#include "cone_volume.h"
#include "redirect_object.h"
#include "font.h"
#include "level_entry.h"
#include "message_body.h"
#include "path_curve_object.h"
#include "pickup.h"
#include "fpu.h"
#include "scope_marker.h"
#include "object_finder.h"
#include "walker_holder.h"
#include "functions/base_object.h"
#include "functions/child_group_object.h"
#include "functions/collider.h"
#include "functions/formatted_output.h"
#include "functions/game_progress.h"
#include "functions/group_marker.h"
#include "functions/heap.h"
#include "functions/iop_file_client.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/path_curve.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_request.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/zone_collider.h"
struct ContactPair;
struct PlacedObject;

struct BaseObject;

struct Mat3;


extern f32 g_gameClock[];

typedef void (*VFnB)(void* self, void* arg);





extern "C" void* FillMemory(void* p, s32 value, s32 size);



void FlushOutputBuffer(OutputBuffer* self);

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
struct StateGraph;
struct PlayingSound;
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* p2, Vec4* p3,
                   f32 fa, f32 fb, f32 fc, f32 fd, f32 fe, f32* p4, U64P* p5);

extern "C" void* FillMemory(void* p, s32 value, s32 size);

extern "C" void* FillMemory(void* p, s32 value, s32 size);

f32 GetWrappedDifference(f32 x, f32 lim, f32 base);





extern f32 g_gameClock[];

struct RampProfile;



void UpdatePathFollowerPace(PathFollower* self);
void AdvancePathFollowerAlongPath(PathFollower* self, s32* out);
void ComputePathFollowerHeadingTarget(PathFollower* self);
void SteerPathFollower(PathFollower* self);


// A quadratic by its three coefficients (func_001D8578).
#include "quadratic_curve.h"



extern f32 g_steerAngleGain;
extern f32 g_steerAngleLimit;
extern f32 g_frameDt;
extern f32 g_steerAngleRamp[3];
extern "C" f32 ArctangentOfRatio(f32 y, f32 x); f32 WrapAngle(f32 a); f32 ClampToMagnitude(f32 a, f32 b);

typedef int Quadword __attribute__((mode(TI)));

void *StoreFloatAsQuadword(u128* out, f32 f);
void* CopyQuadword(u128* out, void* src);
void* StoreQuadword(u128* out, u128 v);

extern "C" void* FillMemory(void* p, s32 value, s32 size);

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

extern f32 g_gameClock[];
void InitHitRequest(HitRequest* self, s32 kind, void* source);

extern f32 g_gameClock[];


extern f32 g_gameClock[];

float g_markerRingTintCurve[4] = {1.0f, 0.0f, -0.75f, 0.0f};
float g_markerRingPulseCurve[4] = {0.699999988f, 0.300000012f, 0.0f, 0.0f};
float g_requestFinishMinSpeedZ = 650.0f;
float g_groundProbeTopOffset = 100.0f;
float g_groundProbeBottomOffset = -100.0f;
float g_groundProbeLift = 50.0f;
float g_attachedContactDamping[2] = {-10.0f, 0.0f};
float g_attachedContactRamp[4] = {250.0f, 0.0f, 1.0f, 4500.0f};
float g_standInSpinRate = 10.0f;
float g_standInPushSpeed = 50.0f;
float g_standInRotationPull[4] = {0.0f, 45.0f, 0.0f, 0.0f};
float g_standInRotationTurn[4] = {0.0f, 2.5f, 0.0f, 0.0f};
float g_standInPositionTurn[4] = {0.0f, 7.5f, 0.0f, 0.0f};
float g_standInAgeCurve[4] = {0.0f, 4.0f, 0.0f, 0.0f};
float g_pathLookAhead = 850.0f;
s32 D_002751D4 = 60;
float g_nitroBoostTime = 1.25f;
float g_nitroCooldown = 0.75f;
float g_leanCurve[4] = {1.35000002f, 0.0f, -0.349999994f, 0.0f};
float g_leanRange[4] = {1.0f, 1.35000002f, 0.0f, 0.0f};
float g_nitroGripCurve[4] = {1.5f, 0.0f, -0.5f, 0.0f};
float g_nitroGripRange[4] = {1.0f, 1.5f, 0.0f, 0.0f};
float g_maxAccelCurve[4] = {9000.0f, 0.0f, -9000.0f, 0.0f};
float g_maxAccelRange[4] = {0.0f, 9000.0f, 0.0f, 0.0f};
float g_nitroEffectFadeCurve[4] = {1.0f, -1.0f, 0.0f, 0.0f};
f32 D_00275250[16] = {
    1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f,
    1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f
};
f32 g_pathFollowerInitV620[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
ObjectLink g_pathFollowerLinks[20] = {
    { 4, 0x416, 0x6B0 }, { 4, 0x417, 0x710 }, { 4, 0x418, 0x770 }, { 4, 0x419, 0x7D0 },
    { 0, 0x41A, 0x6B8 }, { 0, 0x41B, 0x718 }, { 0, 0x41C, 0x778 }, { 0, 0x41D, 0x7D8 },
    { 6, 0x41E, 0x6B4 }, { 6, 0x41F, 0x714 }, { 6, 0x420, 0x774 }, { 6, 0x421, 0x7D4 },
    { 0, 0x422, 0x690 }, { 2, 0x428, 0xB28 }, { 2, 0x429, 0xB2C }, { 2, 0x42A, 0xB44 },
    { 2, 0x42B, 0xB4C }, { 0x22, 0x423, 0xB14 }, { 0x20, 0x424, 0xB18 }, { 0x20, 0x425, 0xB1C }
};
float g_uprightSteerDelay = 1.0f;
f32 g_uprightRampTime = 2.0f;
Vec4 g_uprightPull = { 0.0f, 30.0f, 3.0f, 0.0f };
float g_wheelSlipCurve[4] = {0.0f, 0.00999999978f, 0.0f, 0.0f};
float g_wheelSlipRange[2] = {0.0f, 45.0f};
float g_suspensionDampingGain = 15.0f;
float g_suspensionSpringGain = 90.0f;
float g_suspensionDampingCurve[4] = {0.0f, 0.25f, 0.75f, 0.0f};
float g_suspensionSpringCurve[4] = {0.0f, 0.0f, 1.0f, 0.0f};
float g_airSteerCurve[4] = {0.0f, 0.0f, 1.0f, 0.0f};
float g_airSteerTurn[4] = {0.0f, 2.5f, 0.25f, 0.0f};
float g_driveForceFull = 6000.0f;
float g_gripLimitCap = 11250.0f;
float g_steerRateGain = 7.0f;
float g_steerSpeedCap = 2500.0f;
f32 g_steerSpeedCurve[4] = { 1.0f, -1.0f, 0.0f, 0.0f };
f32 g_headingAlignCurve[4] = { 0.5f, 1.0f, 0.0f, 0.0f };
f32 g_headingAlignRange[2] = { 0.5f, 1.0f };
f32 g_speedRampBelow[4] = { 4000.0f, 0.0f, 2.0f, 0.0f };
f32 g_speedRampAbove[6] = { 2000.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f };
f32 g_wheelSpinCurve[4] = { 0.0f, 0.0333333313f, 0.0f, 0.0f };
f32 g_wheelSpinRange[2] = { 0.0f, 50.0f };
f32 g_forceLeverDrop = -10.0f;
f32 g_paceRamp[4] = { 0.05f, 0.0f, 0.25f, 0.0f };
f32 g_paceChangeInterval[4] = { 1.5f, 2.5f, 0.0f, 0.0f };
f32 g_avoidSpanCurve[4] = { 1000.0f, -0.5f, 0.0f, 0.0f };
f32 g_avoidSpanRange[2] = { 0.0f, 625.0f };
ValueRange g_lateralOffsetRange = { -1300.0f, 1300.0f };
f32 g_lateralOffsetRamp[3] = { 1125.0f, 0.0f, 0.100000001f };
f32 g_turnProbeLength = 750.0f;
f32 g_cornerSpeedFactor[2] = { 1.0f, 0.0f };
f32 g_steerAngleRamp[3] = { 8.0f, 0.0f, 0.25f };
f32 g_steerAngleLimit = 0.7f;
f32 g_steerAngleGain = 0.5f;

struct RingSource {
    u8 pad00[0x40];
    Vec4 v40;              // 0x40
    u8 pad50[0x30];
    Vec4 v80;              // 0x80
};

typedef void (*RingDrawFn)(void* request);
extern "C" f32 Cosine(f32 x);
extern Rgba4 g_defaultModelColor[];

struct RingClamp {
    static f32 Of(f32 x, f32 lo, f32 hi)
    {
        if (x < lo) {
            return lo;
        }
        if (hi < x) {
            return hi;
        }
        return x;
    }
};

// While the player is shocked or burned (or rolls with the Electric Roll page), queues a deferred
// draw of the matching ring (DrawPlayerShockRing, DrawPlayerBurnRing, DrawPlayerElectricRollRing),
// and tints the player's object tree record with a colour pulsing with time while he is
// invulnerable after a charm.
void QueuePlayerEffectRingDraw(Player* self, RingSource* a, void* b)
{
    s32 state = self->subState;
    if (state >= 0x25 && (state < 0x27 || (state == 0x37 && (GetUsableVaultRewards() & VAULT_REWARD_ELECTRIC_ROLL) != 0))) {
        DeferredRequest f;
        (void)FillMemory(&f, 0, 0x80);
        f.f04 = Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Q(self->v140), Vu0::Q(a->v40)), Vu0::Q(a->v80)));
        f.group = 0xD;
        f.arg = self;
        switch (self->subState) {
        case PLAYER_SUBSTATE_ROLL:
            f.callback = (void*)DrawPlayerElectricRollRing;
            break;
        case PLAYER_SUBSTATE_HURT_SHOCKED:
            f.callback = (void*)DrawPlayerShockRing;
            break;
        case PLAYER_SUBSTATE_HURT_BURNED:
            f.callback = (void*)DrawPlayerBurnRing;
            break;
        }
        QueueDeferredRequest(&f);
    }
    {
        Rgba4 c;
        u8 from[4];
        *(u32*)from = 0x800000A0;
        if (self->pulseActive != 0) {
            f32 t;
            if (self->state != PLAYER_STATE_HURT) {
                t = (g_gameClock[1] - self->pulseFadeStart) / self->pulseFadeDuration;
            } else {
                t = 0.0f;
            }
            f32 s = Cosine((g_gameClock[1] - self->pulseStartTime) * 10.0f);
            f32 p = g_markerRingTintCurve[0] + t * (g_markerRingTintCurve[1] + t * g_markerRingTintCurve[2]);
            f32 x = RingClamp::Of(p, g_unitRange.lo, g_unitRange.hi);
            f32 q = g_markerRingPulseCurve[0] + s * (g_markerRingPulseCurve[1] + s * g_markerRingPulseCurve[2]);
            f32 y = RingClamp::Of(q, g_unitRange.lo, g_unitRange.hi);
            f32 w = x * y;
            f32 u = 1.0f - w;
            c.r = (u8)(u * g_defaultModelColor[0].r + w * from[0]);
            c.g = (u8)(u * g_defaultModelColor[0].g + w * from[1]);
            c.b = (u8)(u * g_defaultModelColor[0].b + w * from[2]);
            c.a = g_defaultModelColor[0].a;
        } else {
            c = g_defaultModelColor[0];
        }
        SetObjectTreeRecordValue(self, *(u32*)&c);
    }
}

// Whether the player is hurt: in PLAYER_STATE_HURT 1, or 2 once dying (PLAYER_SUBSTATE_DEATH_KNOCKED
// and up); in other states 1 while invulnerable after a charm, else 0.
s32 GetPlayerHurtPhase(Player* self)
{
    if (self->state != PLAYER_STATE_HURT) {
        return self->pulseActive != 0;
    }
    if (self->subState < PLAYER_SUBSTATE_DEATH_KNOCKED) {
        return 1;
    }
    return 2;
}


// The player recovers from a hit: finishes the switched collider if one was active, then either
// calls the hit's callback or, if there is none, launches the player with his own velocity (z at
// least a minimum) into PLAYER_SUBSTATE_LAUNCHED; clears the jump speed.
void RecoverPlayerFromHit(Player* self)
{
    if (self->hitCounted != 0) {
        FinishSwitchedCollider(self);
        self->hitCounted = 0;
    }
    if (self->lastHit.onPlayerHit != 0) {
        void (*fn)(void*, Player*) = self->lastHit.onPlayerHit;
        self->lastHit.onPlayerHit = 0;
        fn(self->lastHit.context, self);
    } else {
        Vec4 v = self->v150;
        v.z = g_requestFinishMinSpeedZ >? v.z;
        const PlacedObjectDescriptor* d = self->desc02();
        d->m20(self, &v);
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_LAUNCHED);
    }
    self->jumpSpeed = 0.0f;
    self->canDoubleJump = 0;
}

struct HitMessage {
    s32 kind;               // 0x00
    u8 pad04[0x20 - 0x04];
    Vec4 v20;              // 0x20
    f32 f30;                // 0x30
    u8 pad34[0x38 - 0x34];
    Collider* source;       // 0x38
    u8 pad3C[0x50 - 0x3C];
};

struct Oscillator;
struct TreeNode03;
s32 ProbeColliderBelowPoint(Player* self, Collider* col, Vec4* out);
typedef s32 (*MessageHandlerFn)(Collider* self, s32 a, HitRequest* msg);
typedef void (*HitFn)(Collider* self, HitMessage* msg);

// For the player standing on an object (f2438): tests whether the player's feet are inside its
// plane tree (following any oscillator), sends the object a message when the player lands, and
// calls the hit method of each recent hit object whose height range contains the contact point,
// at most every 0.05 s per object.
void NotifyPlayerGroundObject(Player* self)
{
    u32 i;
    // the object's class is not known (a subclass of Collider)
    if (self->containingCollider != 0 && *(s32*)((u8*)self->containingCollider + 0x58C) != 0) {
        Vec4 p;
        Vec4 moved;
        p = self->v140;
        p.z = p.z + g_groundProbeLift;
        if (self->subState == PLAYER_SUBSTATE_WATER_SURVIVE || self->subState == PLAYER_SUBSTATE_DEATH_DROWN) {
            p.z = p.z - 10.0f;
        }
        if (self->containingCollider->oscillatorBlock != 0) {
            ComputeOscillatorDisplacement((Oscillator*)(((void**)self->containingCollider->oscillatorBlock)[3]), 50.0f, &p, 0, &moved, 0, 0);
            u128 s2 = Vu0::Scalar(2.0f);
            u128 s1 = Vu0::Scalar(-1.0f);
            Vu0::Q(p) = Vu0::MulXSum(Vu0::Q(p), s2, Vu0::Q(moved), s1);
        }
        i = FindPlaneTreeNodeForPoint((Vec4*)&p, self->containingCollider->tree.nodes) != 0;
    } else {
        i = 0;
    }
    if (i != 0 && (self->v150.z < 0.0f || !(self->state == PLAYER_STATE_AIR || self->subState == PLAYER_SUBSTATE_TOSSED_TO_SAFETY || self->subState == PLAYER_SUBSTATE_KNOCKED_BACK))) {
        HitRequest msg;
        InitHitRequest(&msg, HIT_KIND_WATER, self->containingCollider);
        if (((MessageHandlerFn)self->containingCollider->desc03()->m47)(self->containingCollider, 0, &msg) != 0) {
            self->desc05()->m4C(self, (void*)&msg);
        }
    }
    Vec4 out;
    if (i == 0 || ProbeColliderBelowPoint(self, self->containingCollider, &out) == 0) {
        return;
    }
    f32 fresh = 0.05f;
    for (i = 0; i < 8; i++) {
        HitStamp* rec = &self->hitStamps[i];
        Collider* obj = rec->obj;
        if (obj == 0) {
            continue;
        }
        if (g_gameClock[1] - rec->time < fresh) {
            continue;
        }
        Collider* list[8];
        s32 count;
        if (IsObjectOfKind(obj, 0x78) != 0) {
            CopyMemory(list, (u8*)&obj->save94, 0x20);
            count = obj->save90;
        } else {
            list[0] = obj;
            count = 1;
        }
        for (s32 j = 0; j < count; j++) {
            Collider* o = list[j];
            Vec4 lo;
            Vec4 hi;
            s32 hit = 0;
            GetObjectWorldPosition(o, &lo);
            // the object's class is not known
            hi = *(Vec4*)((u8*)o + 0x40);
            TransformPointAtTime((PlacedObject*)((BaseObject*)obj)->parent, 0, g_gameClock[2], &hi, 0, 0, 0);
            if (out.z <= lo.z) {
                if (hi.z <= out.z) {
                    hit = 1;
                }
            } else if (out.z <= hi.z) {
                hit = 1;
            }
            if (hit != 0) {
                HitMessage m;
                m.v20 = lo;
                m.v20.z = out.z;
                m.kind = 4;
                // the object's class is not known
                u8* e = *(u8**)((u8*)o + 0x90);
                // the object's class is not known
                if (*(s32*)(e + 0x120) == 1 && *(s32*)(e + 0x1B0) == 2) {
                    m.kind = 0x24;
                    m.source = self->containingCollider;
                }
                ((HitFn*)o->desc)[31](o, &m);
                rec->time = g_gameClock[1];
            }
        }
    }
}


// Casts a short vertical segment at the player's position (shifted back through the collider's
// oscillator motion) against the collider's plane tree; gives 1 and the hit point when it hits.
s32 ProbeColliderBelowPoint(Player* self, Collider* col, Vec4* out)
{
    Vec4 moved;
    Vec4 shift;
    Vec4 start;
    Vec4 end;
    ColliderSpan hit;
    if (col->oscillatorBlock != 0) {
        ComputeOscillatorDisplacement((Oscillator*)(((void**)col->oscillatorBlock)[3]), 50.0f, &self->v140, 0, &moved, 0, 0);
        Vu0::Q(shift) = Vu0::Sub(Vu0::Q(moved), Vu0::Q(self->v140));
    } else {
        shift = g_zeroVector;
    }
    u128 base = Vu0::Sub(Vu0::Q(self->v140), Vu0::Q(shift));
    Vu0::Q(end) = base;
    Vu0::Q(start) = base;
    end.z += g_groundProbeTopOffset;
    start.z += g_groundProbeBottomOffset;
    if (CollectTreeNodeSpans(col->tree.nodes, &end, &start, 0, 1, &hit) == 0) {
        return 0;
    }
    Vu0::Q(*out) = Vu0::Add(Vu0::Q(hit.q[0]), Vu0::Q(shift));
    return 1;
}

struct AttachedSet;

// The player's reaction to touching an attached set: in sub states 6 and 0x2B (while falling) the
// collider's own reaction, in 0x27 and 0x2F a damped force that follows the set's motion at the
// point below the player, otherwise the collider's reaction.
void ApplyPlayerAttachedSetContact(Player* self, Collider* other, f32 t)
{
    switch (self->subState) {
    case PLAYER_SUBSTATE_LAUNCHED:
    case PLAYER_SUBSTATE_KNOCKED_BACK:
        if (self->v150.z < 0.0f) {
            ApplyColliderAttachedSetContact(self, (AttachedSet*)other, t);
        }
        return;
    case PLAYER_SUBSTATE_WATER_SURVIVE:
    case PLAYER_SUBSTATE_DEATH_DROWN: {
        Vec4 point;
        Vec4 local;
        Vec4 q2;
        Vec4 q3;
        Vec4 force;
        Vec4 k;
        f32 next;
        if (ProbeColliderBelowPoint(self, other, &point) == 0) {
            return;
        }
        Vu0::Q(local) = Vu0::Rotate(self->headingMatrix, Vu0::Q(self->headingVelocity));
        GetAttachedSetPointMotion((AttachedSet*)other, &point, (Quad16*)&q2, (Quad16*)&q3);
        Vu0::Q(k) = Vu0::FromFloatAt(g_attachedContactDamping[0]);
        Vu0::Set(force, Vu0::MulX(Vu0::Sub(Vu0::Add(Vu0::Q(self->v150), Vu0::Q(local)), Vu0::Q(q2)), Vu0::Q(k)));
        ApproachValueClampingVelocity(self->v140.z + g_groundProbeLift, self->v150.z - q2.z, point.z, t, g_attachedContactRamp, &next);
        force.z = (next - self->v150.z) / t - self->gravity.z >? force.z;
        AddColliderForce(self, &force);
        return;
    }
    }
    ApplyColliderAttachedSetContact(self, (AttachedSet*)other, t);
}

// Puts the player's stand-in object into play: picks the first of the player's four attached
// objects that is attached (or the fallback), calls the stand-in's methods with it, records the
// start time and sets it running.
void SwapInPlayerStandIn(Player* self)
{
    StandIn* obj = (StandIn*)self->f1518;
    if (obj != 0) {
        BaseObject* s0 = 0;
        u32 i = 0;
        while (i < 4) {
            s0 = (BaseObject*)self->f1508[i];
            if (s0 != 0 && IsObjectAttached(s0) != 0) {
                break;
            }
            i++;
        }
        if (i >= 4) {
            s0 = (BaseObject*)self->f1504;
        }
        obj->desc->m02(obj);
        ((VFnB)((void**)obj->desc)[25])(obj, 0);
        ((VFnB)((void**)obj->desc)[35])(obj, s0);
        obj->startTime = g_gameClock[1];
        obj->running = 1;
        if (s0 != self->f1504) {
            s0->desc->m03(s0);
        }
    }
}

// A stand-in always may contact the player; for anything else asks the ordinary collider test.
s32 TestStandInMayContact(StandIn* self, Collider* value)
{
    if (value == g_player) {
        return 1;
    }
    return TestCollidersMayContact(self, value);
}

extern Quad16 g_zeroQuad;

// k times the vector at p, into dst (the quadword helpers' product).
static inline void StoreScaledQuadword(Vec4* dst, f32 k, u8* p)
{
    Quadword t;
    StoreFloatAsQuadword((u128*)&t, k);
    Quadword tv = t;
    Quadword u;
    CopyQuadword((u128*)&u, p);
    StoreQuadword((u128*)dst, ScaleQuadword(tv, u));
}

// Per-frame update of the stand-in object (a collider that takes the player's place): steers it
// upright, and while running adds a spin, a forward push and gains that grow with its age.
void StepStandIn(StandIn* self, f32 t)
{
    Mat3 upright;
    Vec4 push;
    Vec4 spin;
    Vec4 q50;
    Vec4 q60;
    StepCollider(self, t);
    f32 since = g_gameClock[1] - self->startTime;
    f32 age = g_unitRange.Limit(g_standInAgeCurve[0] + since * (g_standInAgeCurve[1] + since * g_standInAgeCurve[2]));
    RotateMatrixUpright(&self->rot, 0, &upright);
    StoreScaledQuadword(&q50, age, (u8*)g_standInRotationPull);
    StoreScaledQuadword(&q60, age, (u8*)g_standInRotationTurn);
    if (self->running != 0) {
        Vu0::Q(spin) = Vu0::MulX(Vu0::Q(self->rot.r[2]), Vu0::ScalarAt(g_standInSpinRate));
    } else {
        spin = g_zeroVector;
        q50 = *(Vec4*)&g_zeroQuad;
    }
    SteerColliderTowardRotation(self, &upright, (f32*)&q50, &spin, (f32*)&q60, t);
    if (self->running != 0) {
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(self->rot.r[0]), Vu0::ScalarAt(g_standInPushSpeed));
    } else {
        push = g_zeroVector;
    }
    StoreScaledQuadword(&q60, age, (u8*)g_standInPositionTurn);
    SteerColliderTowardPosition(self, 0, 0, &push, (f32*)&q60, t);
}

// Handles the contact as the child group object does and then clears the stand-in's running flag.
void StopStandIn(StandIn* self, ContactPair* pair, s32 kind)
{
    HandleChildGroupObjectContact(self, pair, kind);
    self->running = 0;
}

// Handles the child group notification and, for kind 10 aimed at this stand-in, clears its
// running flag.
void HandleStandInNotification(StandIn* self, s32 kind, ObjectMessage* ref)
{
    HandleChildGroupNotification(self, kind, ref);
    if (kind == 10 && ref->target == self) {
        ((StandIn*)ref->target)->running = 0;
    }
}

// Clears the 16 bytes of the request and fills in its kind and source (the source is also the
// callback's context).
void InitHitRequest(HitRequest* self, s32 kind, void* source) { FillMemory(self, 0, 0x10); self->source = source; self->kind = kind; self->context = source; }

LINKER_REMNANT(func_001D70E8);

// Sets the buffer up to write through the given handle, with no target memory; gives the buffer
// back.
OutputBuffer* InitOutputBuffer(OutputBuffer* self, s32 handle)
{
    self->handle = handle;
    self->targetWord = 0;
    self->capacity = 0;
    self->used = 0;
    self->count = 0;
    self->pending = 0;
    return self;
}

// Sets the buffer up to write into a memory target of the given capacity (no file handle, handle
// -1); gives the buffer back.
OutputBuffer* InitStringOutputBuffer(OutputBuffer* self, u8* target, s32 capacity) { self->target = target; self->capacity = capacity; self->used = 0; self->handle = -1; self->count = 0; self->pending = 0; return self; }

// Flushes the buffer, and frees its memory when bit 0 of the flags is set (the delete form of the
// destructor).
void DestroyOutputBuffer(OutputBuffer* a0, s32 a1)
{
    FlushOutputBuffer(a0);
    if (a1 & 1) FreeObjectMemory(a0);
}

// Appends size bytes to an output buffer: straight into its target memory when it has one (up to
// its capacity), otherwise into its 0x400-byte staging area, flushing each time that fills. Gives
// back the count taken.
s32 AppendToOutputBuffer(OutputBuffer* self, void* src, s32 size)
{
    s32 n = size;
    s32 done = 0;

    if (self->target != 0 && self->capacity != 0 && n != 0) {
        s32 avail = self->capacity - self->used;
        if (avail < n) {
            n -= avail;
        }
    }
    if (n == 0) {
        return 0;
    }
    if (self->target != 0) {
        CopyMemory(self->target + self->used, src, n);
        self->used += n;
        done = n;
    } else if (n > 0) {
        do {
            s32 room = 0x400 - self->pending;
            s32 rem = n - done;
            s32 take = (room < rem) ? room : rem;
            if (take != 0) {
                // address arithmetic over a variable index
                CopyMemory((u8*)self + (self->pending + 0x18), (u8*)src + done, take);
                done += take;
                self->pending += take;
            }
            if (self->pending == 0x400) {
                FlushOutputBuffer(self);
            }
        } while (done < n);
    }
    self->count += done;
    return n;
}

// Writes the pending staged bytes out: to the debug print in 0x80-byte pieces when the buffer has
// no file handle, otherwise to its file; does nothing when it writes to a target memory.
void FlushOutputBuffer(OutputBuffer* self)
{
    u8 buf[0x90];
    s32 done;
    u8* p;
    s32 chunk;
    s32 rem;

    if (self->pending == 0) {
        return;
    }
    if (self->targetWord != 0) {
        return;
    }
    if (self->handle < 0) {
        p = self->buf;
        for (done = 0; done < self->pending; done += chunk) {
            rem = self->pending - done;
            chunk = 0x80;
            if (!(rem > 0x7F)) {
                chunk = rem;
            }
            CopyMemory(buf, p, chunk);
            p += chunk;
            buf[chunk] = 0;
            PrintBuffered("%s", buf);
        }
    } else {
        WriteFile(self->handle, self->buf, self->pending);
    }
    self->pending = 0;
}

// Initialises the switched collider and sets the follower's defaults (wheel radius 50, max speed
// 3000, side limit 1300, grip 2, three laps, its pace curve and blend ends), then resets it.
void InitPathFollower(PathFollower* self)
{
    InitSwitchedCollider(self);
    self->rearWheelRadius = 50.0f;
    self->frontWheelRadius = 50.0f;
    self->maxSpeed = 3000.0f;
    self->sideLimit = 1300.0f;
    self->grip = 2.0f;
    self->lapCount = 3;
    (*(Quad16*)&self->paceBlendCurve) = *(Quad16*)g_pathFollowerInitV620;
    CopyMemory(self->blendEnds, D_00275250, 0x40);
    ResetPathFollower(self);
}

// Starts a path follower: links its objects, creates its state walker, starts three looping
// sounds (engine, second engine, slide) with ids picked by the world's sound bank, finds its
// partner object (id 7), for kind 1 resets two tally captions and tells the objects of mode
// 0x426, notes the wheels' rest positions and resets it.
void StartPathFollower(PathFollower* self)
{
    BaseObject* buf[16];
    s32 id0;
    s32 id1;
    s32 id2;
    StartPlacedObject(self);
    ResolveObjectLinks(self, 0x14, g_pathFollowerLinks);
    self->targetHeading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    if (self->walkerGraph != 0) {
        StateWalker* v = CreateStateWalker((StateGraph*)self->walkerGraph, self, -1, 0);
        self->walker = v;
        SetStateWalkerTarget(v, self->kind == 1 ? 0x484 : 0x384);
    }
    switch (g_currentWorld->soundBank) {
    case 3:
        id0 = self->enabled ? 0x1D2 : 0x1AD;
        id1 = 0x1BB;
        id2 = 0x1AF;
        goto spawn;
    case 5:
        id0 = self->enabled ? 0x2A6 : 0x280;
        id1 = 0x27F;
        id2 = 0x27D;
        goto spawn;
    case 6:
        id0 = self->enabled ? 0x2DE : 0x2DC;
        id1 = 0x2DB;
        id2 = 0x2DD;
    spawn:
        StartSoundEffect(id0, (PlayingSound**)self->engineSoundB, self, 0, 6000.0f, 1000.0f, 1.0f, 0.0f, 0.5f, 0, 0);
        StartSoundEffect(id1, (PlayingSound**)self->engineSoundA, self, 0, 6000.0f, 1000.0f, 1.0f, 0.0f, 0.5f, 0, 0);
        StartSoundEffect(id2, (PlayingSound**)self->slideSound, self, 0, 6000.0f, 1000.0f, 1.0f, 0.0f, 0.5f, 0, 0);
        {
            f32 r = RandomFloatInRange(-0.1f, 0.1f);
            self->slidePitchOffset = self->engineBPitchOffset = self->engineAPitchOffset = self->fB98 = r;
        }
        break;
    default:
        break;
    }
    {
        void* c = FindFirstObjectById(g_currentWorld, 0x104, 7, self);
        if (c != 0) {
            self->f594 = 200.0f;
            self->partner = c;
            self->f598 = c;
        }
    }
    if (self->kind == 1) {
        s32 n = GatherObjectsByMode(self->world, 0x105, 0x426, 0, 0x10, buf);
        for (s32 i = 0; i < n; i++) {
            buf[i]->desc->m17(buf[i], self);
        }
        CounterCaption* boxA = &g_firstTallyCaption;
        CounterCaption* boxB = &g_secondTallyCaption;
        ((U32P*)&boxA->own)->v = 0;
        ((U32P*)&boxB->own)->v = 0;
        boxA->target = &boxA->own;
        boxB->target = &boxB->own;
    }
    for (s32 k = 0; k < 4; k++) {
        FollowerObjectSlot* s = &self->wheels[k];
        s->placedPos = s->obj->pos;
    }
    ResetPathFollower(self);
}

extern f32 g_gameClock[];
extern float g_nitroBoostTime;
extern float g_leanCurve[];
extern float g_leanRange[];
extern float g_nitroGripCurve[];
extern float g_nitroGripRange[];
extern float g_maxAccelCurve[];
extern float g_maxAccelRange[];
extern float g_uprightSteerDelay;
extern f32 g_uprightRampTime;
extern Vec4 g_uprightPull;
extern float g_wheelSlipCurve[];
extern float g_wheelSlipRange[];
extern float g_suspensionDampingGain;
extern float g_suspensionSpringGain;
extern float g_suspensionDampingCurve[];
extern float g_suspensionSpringCurve[];
extern float g_airSteerCurve[];
extern float g_airSteerTurn[];
extern float g_driveForceFull;
extern float g_gripLimitCap;
extern float g_steerRateGain;
extern float g_steerSpeedCap;
extern f32 g_steerSpeedCurve[];
extern f32 g_headingAlignCurve[];
extern f32 g_headingAlignRange[];
extern f32 g_speedRampBelow[];
extern f32 g_speedRampAbove[];
extern f32 g_wheelSpinCurve[];
extern f32 g_wheelSpinRange[];
extern f32 g_forceLeverDrop;

void* StoreFloatAsQuadword(u128* out, f32 f);
void* CopyQuadword(u128* out, void* src);
void* StoreQuadword(u128* out, u128 v);
// The definition's parameters in the order the call below writes them: retail's caller
// evaluates its float arguments there, and only their place in the list decides that.
f32 ApproachValueWithRamp(f32 x, f32 y, f32 z, RampProfile* k, f32* out);

// v made unit length into out; returns its length.
static inline f32 NormalizeInto(Vec4& out, Vec4 v)
{
    u128 len = Vu0::Length(Vu0::Q(v));
    Vu0::Q(out) = Vu0::DivX(Vu0::Q(v), len);
    return Vu0::ToFloat(len);
}

// Per-frame update of a path follower (a vehicle on four wheel slots that follows a curve): a
// suspension-like push at each wheel in contact, a drive and grip value from the push, steering
// torque toward the target heading, and acceleration toward a target speed (limited by grip and
// the lap-based ramps); it also steers the body upright and, in the air, toward a level attitude.
void StepPathFollower(PathFollower* self, f32 dt)
{
    StepCollider(self, dt);
    if (g_gameClock[1] - self->uprightTime > g_uprightSteerDelay && g_gameClock[1] - self->pushedTime > g_uprightRampTime) {
        Mat3 upright;
        RotateMatrixUpright(&self->rot, 0, &upright);
        SteerColliderTowardRotation(self, &upright, (f32*)&g_uprightPull, 0, 0, dt);
    }
    f32 sum = 0.0f;
    u32 i;
    FollowerObjectSlot* s;
    for (i = 0; i < 4; i++) {
        s = &self->wheels[i];
        if (s->contactStamp != self->contactStamp) {
            continue;
        }
        Vec4 a;
        Vec4 b;
        Vec4 dir;
        Vec4 motion;
        Vec4 force;
        Vec4 torque;
        Vec4 accel;
        Vec4 spin;
        s32 front = (s32)i < 2;
        // the object's class is not known
        a = *(Vec4*)((u8*)s->obj8 + 0x40);
        a.z -= front ? self->frontWheelRadius : self->rearWheelRadius;
        TransformPointBetweenFrames(self, 0, &a, &a);
        b = s->obj->v190;
        b.z -= front ? self->frontWheelRadius : self->rearWheelRadius;
        TransformPointBetweenFrames(self, 0, &b, &b);
        Vu0::Q(dir) = Vu0::Sub(Vu0::Q(a), Vu0::Q(b));
        f32 len = NormalizeInto(dir, dir);
        ComputeObjectMotionInFrame(self, 0, &s->contactPoint, &motion, 0, 0, 0);
        u128 axis = Vu0::Q(s->contactDirection);
        u128 side = Vu0::Sub(Vu0::Q(motion), Vu0::MulX(axis, Vu0::Dot(Vu0::Q(motion), axis)));
        f32 slip = Vu0::ToFloatMoved(Vu0::Length(side));
        s->secondEmitterOwed += ((ValueRange*)g_wheelSlipRange)->Clamp(((QuadraticCurve*)g_wheelSlipCurve)->Eval(slip)) * dt;
        f32 along = Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Q(s->contactPoint), Vu0::Q(b)), Vu0::Q(dir))) / len;
        f32 one = 1.0f;
        f32 t;
        if (along < 0.0f) {
            t = 0.0f;
        } else if (one < along) {
            t = one;
        } else {
            t = along;
        }
        // The push's two curves are indexed in place: each address is then formed right before
        // its loads, a life of 3 that loop.c's first pass leaves and its second moves, after the
        // copy of &spin (docs/toolchain/loops.md, "Three invariants ranked by their place").
        f32 push = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(s->contactVelocity), Vu0::Q(motion)), Vu0::Q(dir)))
                       * (g_suspensionDampingCurve[0] + t * (g_suspensionDampingCurve[1] + t * g_suspensionDampingCurve[2])) * g_suspensionDampingGain
                 + Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(s->contactPoint), Vu0::Q(b)), Vu0::Q(dir)))
                       * (g_suspensionSpringCurve[0] + t * (g_suspensionSpringCurve[1] + t * g_suspensionSpringCurve[2])) * g_suspensionSpringGain;
        if (push < 0.0f) {
            continue;
        }
        f32 mass = self->mass;
        push *= mass;
        Vu0::Q(force) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(push));
        Vu0::Q(torque) = Vu0::Cross(Vu0::Sub(Vu0::Q(s->contactPoint), Vu0::Q(self->v140)), Vu0::Q(force));
        *(u128*)&accel = Vu0::DivX(Vu0::Q(force), Vu0::Scalar(mass));
        ApplyColliderInverseInertia(self, &torque, &spin);
        AddColliderForce(self, &accel);
        AddColliderTorque(self, &spin);
        sum += Vu0::ToFloat(Vu0::Dot(Vu0::Q(force), Vu0::Q(self->rot.r[2])));
    }
    if (sum == 0.0f) {
        f32 t = (g_gameClock[1] - self->pushedTime) / g_uprightRampTime;
        f32 k = g_unitRange.Clamp(((QuadraticCurve*)g_airSteerCurve)->Eval(t));
        u8* p = (u8*)g_airSteerTurn;
        Quadword q;
        StoreFloatAsQuadword((u128*)&q, k);
        Quadword qv = q;
        Quadword u;
        CopyQuadword((u128*)&u, p);
        Vec4 turn;
        StoreQuadword((u128*)&turn, ScaleQuadword(qv, u));
        SteerColliderTowardRotation(self, 0, 0, (Vec4*)&g_zeroVector, (f32*)&turn, dt);
    }
    f32 one = 1.0f;
    f32 drive = sum / (self->mass * g_driveForceFull);
    if (drive < 0.0f) {
        drive = 0.0f;
    } else if (one < drive) {
        drive = one;
    }
    self->drive = drive;
    f32 grip = self->activeZone != 0 ? self->activeZone->grip : self->grip;
    // For g_nitroBoostTime after a nitro the traction limit is raised (and the lean below follows
    // the same progress).
    f32 boost = (g_gameClock[1] - self->nitroTime) / g_nitroBoostTime;
    f32 limit = g_gripLimitCap <? grip * sum / self->mass;
    f32 w = ((ValueRange*)g_nitroGripRange)->Clamp(((QuadraticCurve*)g_nitroGripCurve)->Eval(boost));
    if (1.0f < self->pace) {
        w *= self->pace * self->pace;
    }
    limit *= w;
    Vec4 vel;
    Vu0::Q(vel) = Vu0::MulAddX(Vu0::Vec::Of(self->v150), Vu0::Vec::Of(self->v170), Vu0::Vec::ScalarInGpr(dt)).q;
    Vec4 local;
    Vu0::Q(local) = Vu0::RotateTransposed(self->rot, Vu0::Q(vel));
    f32 span = self->wheels[0].obj->v190.x - self->wheels[2].obj->v190.x;
    f32 rate = self->targetSpeed / self->maxSpeed;
    f32 r;
    if (rate < 0.0f) {
        r = 0.0f;
    } else if (1.0f < rate) {
        r = 1.0f;
    } else {
        r = rate;
    }
    r *= g_unitRange.Clamp(((QuadraticCurve*)g_steerSpeedCurve)->Eval(local.x / self->maxSpeed));
    f32 yaw = (local.x <? g_steerSpeedCap) * self->steerAngle;
    f32 r2 = r * self->steerAngle;
    Vec4 spinL;
    Vu0::Q(spinL) = Vu0::RotateTransposed(self->rot, Vu0::Q(self->v160));
    f32 inertia = self->mass * __builtin_fabsf(self->wheels[0].obj->v190.x) / self->inertia.r[2].z;
    Vec4 c;
    c.x = c.y = 0.0f;
    f32 tq = ClampToMagnitude((yaw / span + r2 * g_steerRateGain - spinL.z) / dt, inertia * limit);
    c.z = tq;
    inertia = tq / inertia;
    Vec4 torque2;
    Vu0::Q(torque2) = Vu0::Rotate(self->rot, Vu0::Q(c));
    limit -= __builtin_fabsf(inertia);
    AddColliderTorque(self, &torque2);
    f32 lean = ((ValueRange*)g_leanRange)->Clamp(((QuadraticCurve*)g_leanCurve)->Eval(boost)) * self->pace;
    f32 tilt = (g_leanRange[1] <? lean) / self->pace;
    Vec4 heading;
    ComputePolarOffset((Vec3*)&heading, self->targetHeading, 1.0f, 0.0f);
    f32 h = ((ValueRange*)g_headingAlignRange)->Limit(((QuadraticCurve*)g_headingAlignCurve)->Eval(Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(heading), Vu0::Q(self->rot.r[0])))));
    Vec4 want;
    Mat3 roll;
    BuildAxisAngleMatrix(&g_unitZVector, (spinL.z + c.z * (dt * 0.5f)) * dt, &roll);
    f32 speed;
    if (1.0f < tilt) {
        speed = tilt * self->maxSpeed;
    } else {
        speed = tilt * h * self->targetSpeed;
    }
    Vu0::Q(want) = Vu0::FromFloats(speed, 0.0f, 0.0f);
    Vu0::Q(want) = Vu0::RotateUntied(roll, Vu0::Q(want));
    f32 maxAccel = ((ValueRange*)g_maxAccelRange)->Limit(((QuadraticCurve*)g_maxAccelCurve)->Eval(boost));
    Vec4 delta;
    Vec4 world;
    Vec4 clamped;
    Vu0::Q(delta) = Vu0::DivX(Vu0::Sub(Vu0::Vec::Of(want), Vu0::Vec::Of(local)), Vu0::Vec::ScalarInGpr(dt)).q;
    delta.z = 0.0f;
    ClampVectorLength(&delta, &clamped, limit >? maxAccel);
    if (self->targetSpeed != 0.0f && self->kind == 0) {
        f32 out;
        if (local.x < self->targetSpeed) {
            ApproachValueWithRamp(local.x, self->targetSpeed, dt, (RampProfile*)g_speedRampBelow, &out);
            clamped.x = (out >? maxAccel) <? clamped.x;
        } else {
            ApproachValueWithRamp(local.x, self->targetSpeed, dt, (RampProfile*)g_speedRampAbove, &out);
            clamped.x = out >? clamped.x;
        }
    }
    Vu0::Q(world) = Vu0::Rotate(self->rot, Vu0::Q(clamped));
    AddColliderForce(self, &world);
    for (i = 0; i < 4; i++) {
        s = &self->wheels[i];
        if (s->contactStamp == self->contactStamp) {
            f32 p = ((ValueRange*)g_wheelSpinRange)->Limit(((QuadraticCurve*)g_wheelSpinCurve)->Eval(Vu0::ToFloat(Vu0::Length(Vu0::Q(delta))) * dt));
            s->firstEmitterOwed += p * g_gameClock[2];
        }
    }
    Vec4 tq3;
    Vu0::Q(tq3) = Vu0::Cross(Vu0::MulX(Vu0::Q(self->rot.r[2]), Vu0::ScalarAt(g_forceLeverDrop)), Vu0::MulX(Vu0::Q(world), Vu0::ScalarAt(self->mass)));
    ApplyColliderInverseInertia(self, &tq3, &torque2);
    AddColliderTorque(self, &torque2);
}

// Gives x if it is outside all the spans; otherwise the end of a span that is nearest to x and
// itself outside all of them (FLT_MAX when there is none).
f32 FindNearestValueOutsideSpans(s32 count, ValueRange* spans, f32 x)
{
    if (IsInsideAnyRange(count, spans, x) == 0) {
        return x;
    }
    f32 bestDist = 3.4028234663852886e+38f;
    f32 best = bestDist;
    if (count > 0) {
        ValueRange* s = spans;
        s32 n = count;
        do {
            f32 d = __builtin_fabsf(x - s->lo);
            if (d < bestDist) {
                if (IsInsideAnyRange(count, spans, s->lo) == 0) {
                    best = s->lo;
                    bestDist = d;
                }
            }
            d = __builtin_fabsf(x - s->hi);
            if (d < bestDist) {
                if (IsInsideAnyRange(count, spans, s->hi) == 0) {
                    best = s->hi;
                    bestDist = d;
                }
            }
            s++;
            n--;
        } while (n != 0);
    }
    return best;
}

// For followers the player does not control: eases the pace toward a target and, when the change
// time has come, picks a new target from a curve of the lap and marker number (kept within the
// follower's pace range, with a little random variation) and the next change time.
void UpdatePathFollowerPace(PathFollower* self)
{
    if (self != GetActiveSwitchedCollider()) {
        self->pace = ApproachValueWithRamp(self->pace, self->paceTarget, g_gameClock[2], (RampProfile*)g_paceRamp, 0);
        if (!(g_gameClock[1] < self->paceChangeTime)) {
            f32 one = 1.0f;  // hoisted: retail holds 1.0f in $f3 before the multiply
            s32 idx = 3 * (self->lap - 1) + self->currentMarker->index;
            f32 t = (f32)idx * 0.1f;
            f32 w;
            if (t < 0.0f) {
                w = 0.0f;
            } else if (one < t) {
                w = one;
            } else {
                w = t;
            }
            f32 val = ((QuadraticCurve*)&self->paceCurveA)->Eval(w);
            f32 lo = self->paceMin;
            f32 hi = self->paceMax;
            if (val < lo) {
                val = lo;
            } else if (hi < val) {
                val = hi;
            }
            self->paceTarget = val;
            f32 r = RandomFloatInRange(-0.05f, 0.05f);
            self->paceTarget = self->paceTarget + r;
            f32 r2 = RandomFloatInRange(g_paceChangeInterval[0], g_paceChangeInterval[1]);
            self->paceChangeTime = g_gameClock[1] + r2;
        }
    }
}

// The signed difference lim minus base on a loop of length x, wrapped to within half the loop
// either way.
f32 GetWrappedDifference(f32 x, f32 lim, f32 base)
{
    f32 d = lim - base;
    if (x * 0.5f < d)
        d = d - x;
    else if (d < x * -0.5f)
        d = d + x;
    return d;
}

// Whether self is ahead of other along the path: compares laps first, then the current marker
// index, then the distance along the path (wrapped over the path length).
s32 IsPathFollowerAhead(PathFollower* self, PathFollower* other)
{
    s32 d = self->lap - other->lap;
    if (d > 0) return 1;
    if (d < 0) return 0;
    d = self->currentMarker->index - other->currentMarker->index;
    if (d > 0) return 1;
    if (d < 0) return 0;
    f32 r = GetWrappedDifference(self->pathLength, self->pathDistance, other->pathDistance);
    return 0.0f < r;
}


// Chooses the side offset the follower aims for on its path: collects the lateral spans occupied
// by the other followers on the same path that are not ahead (and the two outside the side
// limit), takes a look-ahead point of the curve, and moves the target to the nearest free value
// outside those spans. Gives the count of nearby followers in *nearby.
void AdvancePathFollowerAlongPath(PathFollower* self, s32* nearby)
{
    PathFollower* list[16];
    ValueRange spans[16];
    Vec4 pos;
    Vec4 tangent;
    Vec4 dir;
    Vec4 lo;
    Vec4 hi;
    Vec4 out;
    s32 n = GatherObjectsById(self->world, 5, 0x19, 0, 0x10, list);
    s32 count = 0;
    s32 k = 0;
    for (s32 i = 0; i < n; i++) {
        PathFollower* o = list[i];
        if (o == self) {
            continue;
        }
        if (o->path != self->path) {
            continue;
        }
        if (IsPathFollowerAhead(self, o)) {
            continue;
        }
        count++;
        f32 d = WrapModulo(o->pathDistance - self->pathDistance, o->pathLength);
        f32 r = ((ValueRange*)g_avoidSpanRange)->Limit(((QuadraticCurve*)g_avoidSpanCurve)->Eval(d));
        if (r <= 0.0f) {
            continue;
        }
        ValueRange* s = &spans[k++];
        s->lo = o->sideOffset - r;
        s->hi = o->sideOffset + r;
    }
    *nearby = count;
    ValueRange* s = &spans[k++];
    s->lo = -1e6f;
    s->hi = -self->sideLimit;
    s = &spans[k++];
    s->lo = self->sideLimit;
    s->hi = 1e6f;
    PathCurve* c = self->path->curve;
    c->vt->m06(c, self->pathDistance + g_pathLookAhead);
    c = self->path->curve;
    if (c->vt->m02) {
        ((void (*)(PathCurve*, f32, Vec4*, Vec4*))c->vt->m02)(c, self->pathDistance + g_pathLookAhead, &pos, &tangent);
    }
    u128 side = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(tangent));
    Vu0::Q(dir) = Vu0::DivX(side, Vu0::Length(side));
    Vu0::Q(lo) = Vu0::MulAddX(Vu0::Q(pos), Vu0::Q(dir), Vu0::ScalarAt(g_lateralOffsetRange.lo));
    Vu0::Q(hi) = Vu0::MulAddX(Vu0::Q(pos), Vu0::Q(dir), Vu0::ScalarAt(g_lateralOffsetRange.hi));
    FindPathCurveNearestTime(self->sidePath->curve, &lo, &hi, &out, 0, &self->sidePathTime, 0, self->sidePathTime);
    f32 ahead = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(out), Vu0::Q(pos)), Vu0::Q(dir)));
    f32 want = ApproachValueWithRamp(self->sideTarget, ahead, g_gameClock[2], (RampProfile*)g_lateralOffsetRamp, 0);
    f32 best = FindNearestValueOutsideSpans(k, spans, want);
    if (!IsInsideRange(&g_lateralOffsetRange, best)) {
        best = want;
    } else {
        if (k > 0) {
            f32 cur = self->sideOffset;
            ValueRange* s = spans;
            s32 j = k;
            do {
                if (cur < best && cur < s->lo && s->lo < best) {
                    best = s->lo;
                } else if (best < cur && s->hi < cur && best < s->lo) {
                    best = s->hi;
                }
                s++;
                j--;
            } while (j != 0);
        }
    }
    self->sideTarget = best;
}


// Works out where the follower should head: a point a fixed distance ahead on the path, shifted
// sideways by the side target, gives the target heading; the target speed is the pace times the
// top speed, capped by a limit object and by the curvature at a probe ahead (sharper turns give a
// lower speed).
void ComputePathFollowerHeadingTarget(PathFollower* self)
{
    Vec4 pos;
    Vec4 tangent;
    Vec4 side;
    Vec4 w;
    Vec4 ahead;
    if (self->path != 0) {
        PathCurve* o = self->path->curve;
        if (o->vt->m02 != 0) {
            ((void (*)(PathCurve*, f32, void*, void*))o->vt->m02)(o, self->pathDistance + g_pathLookAhead, &pos, &tangent);
        }
        u128 base = Vu0::Q(pos);
        u128 c = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(tangent));
        u128 k = Vu0::FromFloatAt(self->sideTarget);
        Vu0::Q(side) = Vu0::DivX(c, Vu0::Length(c));
        Vu0::Set(ahead, k);
        u128 p2 = Vu0::MulAddX(base, Vu0::Q(side), k);
        Vu0::Q(w) = Vu0::Sub(p2, Vu0::Q(self->pos));
        Vu0::Q(pos) = p2;
        self->targetHeading = ArctangentOfRatio(w.y, w.x);
        o = self->path->curve;
        if (o->vt->m02 != 0) {
            ((void (*)(PathCurve*, f32, void*, void*))o->vt->m02)(o, self->pathDistance + g_pathLookAhead + g_turnProbeLength, 0, &ahead);
        }
        f32 turn = ComputeAngleBetweenVectors(&tangent, &ahead, 0);
        self->targetSpeed = self->pace * self->maxSpeed;
        PathEmitters* limit = self->activeZone;
        if (limit != 0) {
            self->targetSpeed = limit->maxSpeed <? self->targetSpeed;
        }
        if (0.0f < turn) {
            f32 v = Fpu::Sqrt(g_cornerSpeedFactor[0] * (g_turnProbeLength / turn) * self->grip * -self->gravity.z);
            if (v < self->targetSpeed) {
                self->targetSpeed = v;
            }
        }
    }
}

// Steers the follower toward its target heading: eases the steering angle toward a clamped
// fraction of the heading error (using the frame time), then sets each wheel's turn rate to the
// target speed over its wheel radius (front two, rear two).
void SteerPathFollower(PathFollower* self)
{
    f32 a = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    f32 b = WrapAngle(self->targetHeading - a);
    f32 c = ClampToMagnitude(g_steerAngleGain * b, g_steerAngleLimit);
    self->steerAngle = ApproachAngleWithRamp(self->steerAngle, c, g_frameDt, (u8*)g_steerAngleRamp, 0);
    for (u32 i = 0; i < 4; i++) {
        FollowerObjectSlot* s = &self->wheels[i];
        if ((s32)i < 2) {
            s->turnRate = self->targetSpeed / self->frontWheelRadius;
        } else {
            s->turnRate = self->targetSpeed / self->rearWheelRadius;
        }

    }
}
