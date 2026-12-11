// SPDX-License-Identifier: CC0-1.0
// The file from 0x1D62E0 to 0x1D7100 (its .data from 0x275140): the player's hits and contacts
// (class 0x07): the hurt rings and the charm pulse queued for drawing, the hurt phase, the
// recovery from a hit, the ground object under him and the probe of it, and his reaction to an
// attached set; then the explosive hat (class 0x3F) he drops, and InitHitRequest. Its start is
// the edge after player_request.cpp (layout/us/files.tsv). Its end is a choice: retail shows no
// file edge from here to path_follower_helpers.cpp (0x1D8E40), whose .rodata and .data run on
// with no padding of a file's own and no static initializer. Its last data (the hat's
// g_explosiveHatAgeCurve) is read by StepExplosiveHat, which ends at 0x1D7018, and the path
// follower's first (g_pathFollowerDefaultBlendEnds) by InitPathFollower at 0x1D73A8, so the
// edge could lie at any function start from 0x1D7018 to 0x1D73A8, or the range could be one
// file; the output buffer between (output_buffer.cpp) is cut out by role, and this file ends
// where it begins, after the linker remnant func_001D70E8. Its name is ours, after what most of
// its functions handle. Written for this project from what retail's code does.
#include "common.h"
#include "oscillator.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "player_state.h"
#include "asm_func.h"
#include "deferred_request.h"
#include "child_group_object.h"
#include "object_message.h"
#include "globals.h"
#include "game_progress.h"
#include "pickup.h"
#include "functions/base_object.h"
#include "functions/child_group_object.h"
#include "functions/collider.h"
#include "functions/game_progress.h"
#include "functions/group_marker.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/player_contact.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_request.h"
#include "functions/script_builtins.h"
#include "functions/switched_collider.h"
#include "functions/math_helpers.h"
#include "functions/attached_set.h"
#include "functions/zone_collider.h"
#include "attached_set.h"
#include "effect_spawner.h"

typedef int Quadword __attribute__((mode(TI)));

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" f32 Cosine(f32 x);

float g_markerRingTintCurve[4] = {1.0f, 0.0f, -0.75f, 0.0f};
float g_markerRingPulseCurve[4] = {0.699999988f, 0.300000012f, 0.0f, 0.0f};
float g_requestFinishMinSpeedZ = 650.0f;
float g_groundProbeTopOffset = 100.0f;
float g_groundProbeBottomOffset = -100.0f;
float g_groundProbeLift = 50.0f;
float g_attachedContactDamping[2] = {-10.0f, 0.0f};
float g_attachedContactRamp[4] = {250.0f, 0.0f, 1.0f, 4500.0f};
float g_explosiveHatSpinRate = 10.0f;
float g_explosiveHatPushSpeed = 50.0f;
float g_explosiveHatRotationPull[4] = {0.0f, 45.0f, 0.0f, 0.0f};
float g_explosiveHatRotationTurn[4] = {0.0f, 2.5f, 0.0f, 0.0f};
float g_explosiveHatPositionTurn[4] = {0.0f, 7.5f, 0.0f, 0.0f};
float g_explosiveHatAgeCurve[4] = {0.0f, 4.0f, 0.0f, 0.0f};

// What QueuePlayerEffectRingDraw measures the ring's depth by [inference: the camera, whose
// position is at 0x40 and first rotation row at 0x80 (camera.h)].
struct RingSource {
    u8 pad00[0x40];
    Vec4 viewPos;          // 0x40: the depth is measured from it
    u8 pad50[0x30];
    Vec4 viewAxis;         // 0x80: along it
};

// x limited to lo..hi.
static inline f32 ClampFloat(f32 x, f32 lo, f32 hi)
{
    if (x < lo) {
        return lo;
    }
    if (hi < x) {
        return hi;
    }
    return x;
}

// While the player is shocked or burned (or rolls with the Electric Roll page), queues a deferred
// draw of the matching ring (DrawPlayerShockRing, DrawPlayerBurnRing, DrawPlayerElectricRollRing),
// and tints the player's object tree record with a color pulsing with time while he is
// invulnerable after a charm.
void QueuePlayerEffectRingDraw(Player* self, RingSource* view, void* unused)
{
    // The ring of the hurt or rolling state, drawn after the world in depth order.
    s32 state = self->subState;
    if (state >= PLAYER_SUBSTATE_HURT_SHOCKED && (state <= PLAYER_SUBSTATE_HURT_BURNED || (state == PLAYER_SUBSTATE_ROLL && (GetUsableVaultRewards() & VAULT_REWARD_ELECTRIC_ROLL) != 0))) {
        DeferredRequest draw;
        FillMemory(&draw, 0, sizeof(draw));
        draw.depth = Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(view->viewPos)), Vu0::Q(view->viewAxis)));
        draw.group = 0xD;
        draw.arg = self;
        switch (self->subState) {
        case PLAYER_SUBSTATE_ROLL:
            draw.callback = (void*)DrawPlayerElectricRollRing;
            break;
        case PLAYER_SUBSTATE_HURT_SHOCKED:
            draw.callback = (void*)DrawPlayerShockRing;
            break;
        case PLAYER_SUBSTATE_HURT_BURNED:
            draw.callback = (void*)DrawPlayerBurnRing;
            break;
        }
        QueueDeferredRequest(&draw);
    }
    // The tint: pulse toward red while invulnerable after a charm, fading out over the pulse's
    // duration.
    {
        Rgba4 tint;
        u8 pulseColor[4];
        *(u32*)pulseColor = 0x800000A0; // red A0, alpha 80
        if (self->pulseActive != 0) {
            f32 fade;
            if (self->state != PLAYER_STATE_HURT) {
                fade = (g_gameClock.time - self->pulseFadeStart) / self->pulseFadeDuration;
            } else {
                fade = 0.0f;
            }
            f32 wave = Cosine((g_gameClock.time - self->pulseStartTime) * 10.0f);
            f32 fadeCurve = g_markerRingTintCurve[0] + fade * (g_markerRingTintCurve[1] + fade * g_markerRingTintCurve[2]);
            f32 fadeWeight = ClampFloat(fadeCurve, g_unitRange.lo, g_unitRange.hi);
            f32 waveCurve = g_markerRingPulseCurve[0] + wave * (g_markerRingPulseCurve[1] + wave * g_markerRingPulseCurve[2]);
            f32 waveWeight = ClampFloat(waveCurve, g_unitRange.lo, g_unitRange.hi);
            f32 pulseWeight = fadeWeight * waveWeight;
            f32 baseWeight = 1.0f - pulseWeight;
            tint.r = (u8)(baseWeight * g_defaultModelColor.r + pulseWeight * pulseColor[0]);
            tint.g = (u8)(baseWeight * g_defaultModelColor.g + pulseWeight * pulseColor[1]);
            tint.b = (u8)(baseWeight * g_defaultModelColor.b + pulseWeight * pulseColor[2]);
            tint.a = g_defaultModelColor.a;
        } else {
            tint = g_defaultModelColor.color;
        }
        SetObjectTreeRecordValue(self, *(u32*)&tint);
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
// least a minimum) into PLAYER_SUBSTATE_LAUNCHED; clears his steering in the air.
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
        Vec4 v = self->velocity;
        v.z = g_requestFinishMinSpeedZ >? v.z;
        const PlacedObjectDescriptor* d = self->desc02();
        d->setVelocity(self, &v);
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_LAUNCHED);
    }
    self->airSteerSpeed = 0.0f;
    self->canDoubleJump = 0;
}

struct HitMessage {
    s32 kind;               // 0x00
    u8 pad04[0x20 - 0x04];
    Vec4 point;             // 0x20: where the hit is: the member's position at the height of the point found
    f32 f30;                // 0x30
    u8 pad34[0x38 - 0x34];
    Collider* source;       // 0x38
    u8 pad3C[0x50 - 0x3C];
};

// For the player standing in an attached set (containingCollider): tests whether the player's feet are inside its
// plane tree (following any oscillator), sends the object a message when the player lands, and
// calls the hit method of each recent hit object whose height range contains the contact point,
// at most every 0.05 s per object.
void NotifyPlayerGroundObject(Player* self)
{
    u32 inWater;
    // the player rides an attached set (message 10 names it; HandleAttachedSetNotification's 11 releases it)
    if (self->containingCollider != 0 && ((AttachedSet*)self->containingCollider)->isWater != 0) {
        Vec4 feet;
        Vec4 moved;
        feet = self->worldPos;
        feet.z = feet.z + g_groundProbeLift;
        if (self->subState == PLAYER_SUBSTATE_WATER_SURVIVE || self->subState == PLAYER_SUBSTATE_DEATH_DROWN) {
            feet.z = feet.z - 10.0f;
        }
        // Take the set's wave motion back out of the point: feet - (moved - feet)
        if (self->containingCollider->oscillatorPart != 0) {
            ComputeOscillatorDisplacement(self->containingCollider->oscillatorPart->owner, 50.0f, &feet, 0, &moved, 0, 0);
            Vu0::Q(feet) = Vu0::MulXSum(Vu0::Q(feet), Vu0::Scalar(2.0f), Vu0::Q(moved), Vu0::Scalar(-1.0f));
        }
        inWater = FindPlaneTreeNodeForPoint(&feet, self->containingCollider->tree.nodes) != 0;
    } else {
        inWater = 0;
    }
    // Feet in the water (falling, or not in the air): the water takes him.
    if (inWater != 0 && (self->velocity.z < 0.0f || !(self->state == PLAYER_STATE_AIR || self->subState == PLAYER_SUBSTATE_TOSSED_TO_SAFETY || self->subState == PLAYER_SUBSTATE_KNOCKED_BACK))) {
        HitRequest hit;
        InitHitRequest(&hit, HIT_KIND_WATER, self->containingCollider);
        if (self->containingCollider->desc03()->prepareHit(self->containingCollider, 0, &hit) != 0) {
            self->desc05()->applyHit(self, &hit);
        }
    }
    Vec4 surface;
    if (inWater == 0 || ProbeColliderBelowPoint(self, self->containingCollider, &surface) == 0) {
        return;
    }
    // On the surface: each recently struck member whose height span holds the point is told,
    // at most every 0.05 seconds.
    f32 minInterval = 0.05f;
    for (u32 i = 0; i < 8; i++) {
        HitStamp* stamp = &self->hitStamps[i];
        MemberObject* struck = stamp->obj;
        if (struck == 0) {
            continue;
        }
        if (g_gameClock.time - stamp->time < minInterval) {
            continue;
        }
        // A member group stands for its members, a lone member for itself
        MemberObject* members[8];
        s32 count;
        if (IsObjectOfKind(struck, CLASS_GROUP_MEMBERS) != 0) {
            CopyMemory(members, ((MemberGroup*)struck)->members, sizeof(members));
            count = ((MemberGroup*)struck)->count;
        } else {
            members[0] = struck;
            count = 1;
        }
        for (s32 j = 0; j < count; j++) {
            RecordMember* member = (RecordMember*)members[j];
            Vec4 lo;
            Vec4 hi;
            s32 inSpan = 0;
            // The member's span: from where it is to where it will be this frame
            GetObjectWorldPosition(member, &lo);
            hi = member->pos;
            TransformPointAtTime((PlacedObject*)struck->parent, 0, g_gameClock.dt, &hi, 0, 0, 0);
            if (surface.z <= lo.z) {
                if (hi.z <= surface.z) {
                    inSpan = 1;
                }
            } else if (surface.z <= hi.z) {
                inSpan = 1;
            }
            if (inSpan != 0) {
                // Message 4, or 0x24 naming the set for a member that spawns effect kind 2
                HitMessage message;
                message.point = lo;
                message.point.z = surface.z;
                message.kind = 4;
                EffectSpawnerRecord* spawner = member->rec;
                if (spawner->effectMode == 1 && spawner->effectKind == 2) {
                    message.kind = 0x24;
                    message.source = self->containingCollider;
                }
                member->desc->receiveMessage(member, &message);
                stamp->time = g_gameClock.time;
            }
        }
    }
}

// Casts a short vertical segment at the player's position (shifted back through the collider's
// oscillator motion) against the collider's plane tree; gives 1 and the hit point when it hits.
s32 ProbeColliderBelowPoint(Player* self, Collider* collider, Vec4* hitPoint)
{
    Vec4 moved;
    Vec4 shift;
    Vec4 bottom;
    Vec4 top;
    ColliderSpan span;
    // How far the collider's wave motion moves the player's position
    if (collider->oscillatorPart != 0) {
        ComputeOscillatorDisplacement(collider->oscillatorPart->owner, 50.0f, &self->worldPos, 0, &moved, 0, 0);
        Vu0::Q(shift) = Vu0::Sub(Vu0::Q(moved), Vu0::Q(self->worldPos));
    } else {
        shift = g_zeroVector;
    }
    // A segment from 100 above to 100 below the unshifted position, against the plane tree
    u128 base = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(shift));
    Vu0::Q(top) = base;
    Vu0::Q(bottom) = base;
    top.z += g_groundProbeTopOffset;
    bottom.z += g_groundProbeBottomOffset;
    if (CollectTreeNodeSpans(collider->tree.nodes, &top, &bottom, 0, 1, &span) == 0) {
        return 0;
    }
    // The hit, moved back with the wave
    Vu0::Q(*hitPoint) = Vu0::Add(Vu0::Q(span.q[0]), Vu0::Q(shift));
    return 1;
}

// The player's reaction to touching an attached set: launched or knocked back, the collider's own
// reaction while falling; swimming or drowning, a damped force that follows the set's motion at
// the point below the player; otherwise the collider's reaction.
void ApplyPlayerAttachedSetContact(Player* self, Collider* other, f32 dt)
{
    switch (self->subState) {
    case PLAYER_SUBSTATE_LAUNCHED:
    case PLAYER_SUBSTATE_KNOCKED_BACK:
        if (self->velocity.z < 0.0f) {
            ApplyColliderAttachedSetContact(self, (AttachedSet*)other, dt);
        }
        return;
    case PLAYER_SUBSTATE_WATER_SURVIVE:
    case PLAYER_SUBSTATE_DEATH_DROWN: {
        Vec4 point;
        Vec4 ownMotion;
        Vec4 setVelocity;
        Vec4 setOther;
        Vec4 force;
        Vec4 damping;
        f32 nextSpeedZ;
        // Swimming or drowning: float with the set's motion at the point below him.
        if (ProbeColliderBelowPoint(self, other, &point) == 0) {
            return;
        }
        // Drag toward the set's velocity: -10 times his velocity (with his own motion) less the set's
        Vu0::Q(ownMotion) = Vu0::Rotate(self->headingMatrix, Vu0::Q(self->headingVelocity));
        GetAttachedSetPointMotion((AttachedSet*)other, &point, &setVelocity, &setOther);
        Vu0::Q(damping) = Vu0::FromFloatAt(g_attachedContactDamping[0]);
        Vu0::Set(force, Vu0::MulX(Vu0::Sub(Vu0::Add(Vu0::Q(self->velocity), Vu0::Q(ownMotion)), Vu0::Q(setVelocity)), Vu0::Q(damping)));
        // Upward, at least the force that brings his height to the surface's
        ApproachValueClampingVelocity(self->worldPos.z + g_groundProbeLift, self->velocity.z - setVelocity.z, point.z, dt, g_attachedContactRamp, &nextSpeedZ);
        force.z = (nextSpeedZ - self->velocity.z) / dt - self->gravity.z >? force.z;
        AddColliderForce(self, &force);
        return;
    }
    }
    ApplyColliderAttachedSetContact(self, (AttachedSet*)other, dt);
}

// Drops the player's explosive hat (the Mine power-up): the script built-in
// DropScriptPlayerExplosiveHat calls it [inference: from the mine-drop clip's script,
// Player::mineDropAnim]. The hat takes the place of the first attached of wornHats (the hats Sly
// wears [inference]), else of hatDropMount, moves to the world root, starts running
// (StepExplosiveHat spins it and pushes it forward until it touches something), and the worn one
// is taken out of the world.
void DropPlayerExplosiveHat(Player* self)
{
    ExplosiveHat* hat = self->mine;
    if (hat != 0) {
        BaseObject* target = 0;
        u32 i = 0;
        while (i < 4) {
            target = self->wornHats[i];
            if (target != 0 && IsObjectAttached(target) != 0) {
                break;
            }
            i++;
        }
        if (i >= 4) {
            target = self->hatDropMount;
        }
        hat->desc->addToParent(hat);
        hat->desc02()->reparent(hat, 0);
        hat->desc02()->copyFrameFrom(hat, (PlacedObject*)target);
        hat->startTime = g_gameClock.time;
        hat->running = 1;
        if (target != self->hatDropMount) {
            target->desc->removeFromParent(target);
        }
    }
}

// The explosive hat always may contact the player; for anything else asks the ordinary collider test.
s32 TestExplosiveHatMayContact(ExplosiveHat* self, Collider* value)
{
    if (value == g_player) {
        return 1;
    }
    return TestCollidersMayContact(self, value);
}

// scale times the vector at source, into dst (the quadword helpers' product).
static inline void StoreScaledQuadword(Vec4* dst, f32 scale, f32* source)
{
    Quadword scaleQuad;
    StoreFloatAsQuadword((u128*)&scaleQuad, scale);
    Quadword scaleArg = scaleQuad;
    Quadword vector;
    CopyQuadword((u128*)&vector, source);
    StoreQuadword((u128*)dst, ScaleQuadword(scaleArg, vector));
}

// Per-frame update of the explosive hat: steers it upright, and while running (from its drop until
// it touches something) adds a spin about its up axis, a forward push and gains that grow with
// its age.
void StepExplosiveHat(ExplosiveHat* self, f32 dt)
{
    Mat3 upright;
    Vec4 push;
    Vec4 spin;
    Vec4 rotationPull;
    Vec4 turnGains;
    StepCollider(self, dt);
    // Gains that grow with its age (0 to 1 over a quarter second); it spins and pushes forward
    // only while running.
    f32 since = g_gameClock.time - self->startTime;
    f32 age = g_unitRange.Limit(g_explosiveHatAgeCurve[0] + since * (g_explosiveHatAgeCurve[1] + since * g_explosiveHatAgeCurve[2]));
    // Turn toward upright, spinning about its up axis while running
    RotateMatrixUpright(&self->rot, 0, &upright);
    StoreScaledQuadword(&rotationPull, age, g_explosiveHatRotationPull);
    StoreScaledQuadword(&turnGains, age, g_explosiveHatRotationTurn);
    if (self->running != 0) {
        Vu0::Q(spin) = Vu0::MulX(Vu0::Q(self->rot.r[2]), Vu0::ScalarAt(g_explosiveHatSpinRate));
    } else {
        spin = g_zeroVector;
        rotationPull = *(Vec4*)&g_zeroQuad;
    }
    SteerColliderTowardRotation(self, &upright, (f32*)&rotationPull, &spin, (f32*)&turnGains, dt);
    // Push along its forward axis while running
    if (self->running != 0) {
        Vu0::Q(push) = Vu0::MulX(Vu0::Q(self->rot.r[0]), Vu0::ScalarAt(g_explosiveHatPushSpeed));
    } else {
        push = g_zeroVector;
    }
    StoreScaledQuadword(&turnGains, age, g_explosiveHatPositionTurn);
    SteerColliderTowardPosition(self, 0, 0, &push, (f32*)&turnGains, dt);
}

// Handles the contact as the child group object does and then stops the hat's run.
void StopExplosiveHat(ExplosiveHat* self, ContactPair* pair, s32 kind)
{
    HandleChildGroupObjectContact(self, pair, kind);
    self->running = 0;
}

// Handles the child group notification (which sets off the blast at once when it is aimed at the
// hat and contactMode allows it) and, for message 10 aimed at this hat, stops its run.
void HandleExplosiveHatNotification(ExplosiveHat* self, s32 kind, ObjectMessage* message)
{
    HandleChildGroupNotification(self, kind, message);
    if (kind == OBJECT_NOTIFY_CONTACT_BEGAN && message->target == self) {
        ((ExplosiveHat*)message->target)->running = 0;
    }
}

// Clears the 16 bytes of the request and fills in its kind and source (the source is also the
// callback's context).
void InitHitRequest(HitRequest* self, s32 kind, void* source) { FillMemory(self, 0, sizeof(*self)); self->source = (PlacedObject*)source; self->kind = kind; self->context = source; }

LINKER_REMNANT(func_001D70E8);
