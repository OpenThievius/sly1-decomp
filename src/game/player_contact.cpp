// SPDX-License-Identifier: CC0-1.0
// The file from 0x1D62E0 to 0x1D6CB0 (its .data from 0x275140): the player's hits and contacts
// (class 0x07): the hurt rings and the charm pulse queued for drawing, the hurt phase, the
// recovery from a hit, the ground object under him and the probe of it, and his reaction to an
// liquid volume. Its start is the edge after player_request.cpp (layout/us/files.tsv). Its end is
// a choice: retail shows no file edge from here to path_follower_helpers.cpp (0x1D8E40), whose
// .rodata and .data run on with no padding of a file's own and no static initializer, and the
// cut before the explosive hat is by role (explosive_hat.cpp, whose head gives the range). Its
// name is ours, after what its functions handle. Written for this project from what retail's
// code does.
#include "common.h"
#include "oscillator.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "player_state.h"
#include "deferred_request.h"
#include "globals.h"
#include "game_progress.h"
#include "pickup.h"
#include "functions/collider.h"
#include "functions/game_progress.h"
#include "functions/group_marker.h"
#include "functions/heap.h"
#include "functions/oscillator.h"
#include "functions/player_contact.h"
#include "functions/explosive_hat.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_request.h"
#include "functions/switched_collider.h"
#include "functions/math_helpers.h"
#include "functions/liquid_volume.h"
#include "functions/zone_collider.h"
#include "liquid_volume.h"
#include "effect_spawner.h"

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" f32 Cosine(f32 x);

float g_charmPulseFadeCurve[4] = {1.0f, 0.0f, -0.75f, 0.0f};
float g_charmPulseWaveCurve[4] = {0.699999988f, 0.300000012f, 0.0f, 0.0f};
float g_hitRecoverHopSpeed = 650.0f;
float g_waterProbeTop = 100.0f;
float g_waterProbeBottom = -100.0f;
float g_waterFeetLift = 50.0f;
float g_swimDrag[2] = {-10.0f, 0.0f};
float g_swimSurfaceRamp[4] = {250.0f, 0.0f, 1.0f, 4500.0f};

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
            f32 fadeCurve = g_charmPulseFadeCurve[0] + fade * (g_charmPulseFadeCurve[1] + fade * g_charmPulseFadeCurve[2]);
            f32 fadeWeight = ClampFloat(fadeCurve, g_unitRange.lo, g_unitRange.hi);
            f32 waveCurve = g_charmPulseWaveCurve[0] + wave * (g_charmPulseWaveCurve[1] + wave * g_charmPulseWaveCurve[2]);
            f32 waveWeight = ClampFloat(waveCurve, g_unitRange.lo, g_unitRange.hi);
            f32 pulseWeight = fadeWeight * waveWeight;
            f32 baseWeight = 1.0f - pulseWeight;
            tint.r = (u8)(baseWeight * g_defaultOutlineColor.r + pulseWeight * pulseColor[0]);
            tint.g = (u8)(baseWeight * g_defaultOutlineColor.g + pulseWeight * pulseColor[1]);
            tint.b = (u8)(baseWeight * g_defaultOutlineColor.b + pulseWeight * pulseColor[2]);
            tint.a = g_defaultOutlineColor.a;
        } else {
            tint = g_defaultOutlineColor.color;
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
        v.z = g_hitRecoverHopSpeed >? v.z;
        const PlacedObjectDescriptor* d = self->desc02();
        d->setVelocity(self, &v);
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_LAUNCHED);
    }
    self->airSteerSpeed = 0.0f;
    self->canDoubleJump = 0;
}

// The message UpdatePlayerWaterContact sends a struck member through its slot 27: a spawn message
// (SpawnMessage, effect_spawner.cpp), kind being its flags (SPAWN_MESSAGE_POINT, with
// SPAWN_MESSAGE_FOUND for 0x24).
struct HitMessage {
    s32 kind;               // 0x00
    u8 pad04[0x20 - 0x04];
    Vec4 point;             // 0x20: where the hit is: the member's position at the height of the point found
    f32 scale;              // 0x30: SpawnMessage::scale, read only with SPAWN_MESSAGE_SCALE or
                            // SPAWN_MESSAGE_EFFECT_SCALE, which this message never sets: left unset
    u8 pad34[0x38 - 0x34];
    Collider* source;       // 0x38
    u8 pad3C[0x50 - 0x3C];
};

// For the player in a liquid volume that drowns him (containingCollider, drownsPlayer): when his
// feet are inside its plane tree (the waves' offset taken out) while he falls or is not airborne,
// the volume hits him with HIT_KIND_WATER; at its surface, each recently struck member whose motion
// this frame crosses the surface is told (message 4, or 0x24 naming the volume), at most every
// 0.05 s per object.
void UpdatePlayerWaterContact(Player* self)
{
    u32 inWater;
    // the liquid volume the player is in (message 10 names it; HandleLiquidVolumeNotification's 11 releases it)
    if (self->containingCollider != 0 && ((LiquidVolume*)self->containingCollider)->drownsPlayer != 0) {
        Vec4 feet;
        Vec4 moved;
        feet = self->worldPos;
        feet.z = feet.z + g_waterFeetLift;
        if (self->subState == PLAYER_SUBSTATE_WATER_SURVIVE || self->subState == PLAYER_SUBSTATE_DEATH_DROWN) {
            feet.z = feet.z - 10.0f;
        }
        // Take the volume's wave motion back out of the point: feet - (moved - feet)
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
    if (inWater == 0 || ProbeColliderSurfaceAtPlayer(self, self->containingCollider, &surface) == 0) {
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
                // Message 4, or 0x24 naming the volume for a member that spawns effect kind 2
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
s32 ProbeColliderSurfaceAtPlayer(Player* self, Collider* collider, Vec4* hitPoint)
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
    top.z += g_waterProbeTop;
    bottom.z += g_waterProbeBottom;
    if (CollectTreeNodeSpans(collider->tree.nodes, &top, &bottom, 0, 1, &span) == 0) {
        return 0;
    }
    // The hit, moved back with the wave
    Vu0::Q(*hitPoint) = Vu0::Add(Vu0::Q(span.q[0]), Vu0::Q(shift));
    return 1;
}

// The player's reaction to touching a liquid volume: launched or knocked back, the collider's own
// reaction while falling; swimming or drowning, a damped force toward the liquid's flow at the
// point below the player and a rise to its surface; otherwise the collider's reaction.
void ApplyPlayerLiquidContact(Player* self, Collider* other, f32 dt)
{
    switch (self->subState) {
    case PLAYER_SUBSTATE_LAUNCHED:
    case PLAYER_SUBSTATE_KNOCKED_BACK:
        if (self->velocity.z < 0.0f) {
            ApplyColliderLiquidContact(self, (LiquidVolume*)other, dt);
        }
        return;
    case PLAYER_SUBSTATE_WATER_SURVIVE:
    case PLAYER_SUBSTATE_DEATH_DROWN: {
        Vec4 point;
        Vec4 ownMotion;
        Vec4 flowVelocity;
        Vec4 flowSpin;
        Vec4 force;
        Vec4 damping;
        f32 nextSpeedZ;
        // Swimming or drowning: float with the liquid's flow at the point below him.
        if (ProbeColliderSurfaceAtPlayer(self, other, &point) == 0) {
            return;
        }
        // Drag toward the flow: -10 times his velocity (with his own motion) less the flow's
        Vu0::Q(ownMotion) = Vu0::Rotate(self->headingMatrix, Vu0::Q(self->headingVelocity));
        GetLiquidFlowAtPoint((LiquidVolume*)other, &point, &flowVelocity, &flowSpin);
        Vu0::Q(damping) = Vu0::FromFloatAt(g_swimDrag[0]);
        Vu0::Set(force, Vu0::MulX(Vu0::Sub(Vu0::Add(Vu0::Q(self->velocity), Vu0::Q(ownMotion)), Vu0::Q(flowVelocity)), Vu0::Q(damping)));
        // Upward, at least the force that brings his height to the surface's
        ApproachValueClampingVelocity(self->worldPos.z + g_waterFeetLift, self->velocity.z - flowVelocity.z, point.z, dt, g_swimSurfaceRamp, &nextSpeedZ);
        force.z = (nextSpeedZ - self->velocity.z) / dt - self->gravity.z >? force.z;
        AddColliderForce(self, &force);
        return;
    }
    }
    ApplyColliderLiquidContact(self, (LiquidVolume*)other, dt);
}
