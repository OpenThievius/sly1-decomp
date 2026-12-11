// SPDX-License-Identifier: CC0-1.0
// From 0x1D62E0 to 0x1D8E40: classes 0x07 and 0x3F, the output buffer and the first of class
// 0x19's functions. Its .data runs from 0x275140 to 0x2754FC; its .rodata is the "%s" of
// FlushOutputBuffer and the float of FindNearestValueOutsideSpans (0x24DC90 to 0x24DC98). Its start is an edge retail
// proves. Its end is a choice: the cut before path_follower_helpers.cpp, made on loop.c's threshold (that
// file's head), which no boundary signal shows. Between the two it could still be several files.
// Its name is ours, after its largest family, the path follower's start and steps (class 0x19),
// whose other functions follow in path_follower_helpers.cpp and world.cpp.
#include "common.h"
#include "class_id.h"
#include "oscillator.h"
#include "game_clock.h"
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
#include "chain_link.h"
#include "font.h"
#include "level_entry.h"
#include "message_body.h"
#include "path_curve_object.h"
#include "pickup.h"
#include "fpu.h"
#include "scope_marker.h"
#include "object_finder.h"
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
#include "functions/path_follower.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_request.h"
#include "functions/script_builtins.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/attached_set.h"
#include "functions/world.h"
#include "functions/zone_collider.h"
#include "point_object.h"
#include "attached_set.h"
#include "effect_spawner.h"
#include "functions/sound_system.h"

// A quadratic by its three coefficients (UpdatePathFollowerPace).
#include "quadratic_curve.h"
#include "math_constants.h"

typedef int Quadword __attribute__((mode(TI)));

// The output buffer's staging area (AppendToOutputBuffer flushes when it holds this many bytes;
// the struct declares only the first 0x80) and the most FlushOutputBuffer prints at once.
#define OUTPUT_BUFFER_STAGING_SIZE 0x400
#define OUTPUT_BUFFER_PRINT_PIECE 0x80

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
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
float g_pathLookAhead = 850.0f;
s32 g_pathFollowerTallyGoal = 60;
float g_nitroBoostTime = 1.25f;
float g_nitroCooldown = 0.75f;
float g_leanCurve[4] = {1.35000002f, 0.0f, -0.349999994f, 0.0f};
float g_leanRange[4] = {1.0f, 1.35000002f, 0.0f, 0.0f};
float g_nitroGripCurve[4] = {1.5f, 0.0f, -0.5f, 0.0f};
float g_nitroGripRange[4] = {1.0f, 1.5f, 0.0f, 0.0f};
float g_maxAccelCurve[4] = {9000.0f, 0.0f, -9000.0f, 0.0f};
float g_maxAccelRange[4] = {0.0f, 9000.0f, 0.0f, 0.0f};
float g_nitroEffectFadeCurve[4] = {1.0f, -1.0f, 0.0f, 0.0f};
f32 g_pathFollowerDefaultBlendEnds[16] = {
    1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f,
    1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f
};
f32 g_pathFollowerDefaultPaceBlendCurve[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
ObjectLink g_pathFollowerLinks[20] = {
    { 4, 0x416, offsetof(PathFollower, wheels[0].obj) },
    { 4, 0x417, offsetof(PathFollower, wheels[1].obj) },
    { 4, 0x418, offsetof(PathFollower, wheels[2].obj) },
    { 4, 0x419, offsetof(PathFollower, wheels[3].obj) },
    { 0, 0x41A, offsetof(PathFollower, wheels[0].startPoint) },
    { 0, 0x41B, offsetof(PathFollower, wheels[1].startPoint) },
    { 0, 0x41C, offsetof(PathFollower, wheels[2].startPoint) },
    { 0, 0x41D, offsetof(PathFollower, wheels[3].startPoint) },
    { 6, 0x41E, offsetof(PathFollower, wheels[0].obj2) },
    { 6, 0x41F, offsetof(PathFollower, wheels[1].obj2) },
    { 6, 0x420, offsetof(PathFollower, wheels[2].obj2) },
    { 6, 0x421, offsetof(PathFollower, wheels[3].obj2) },
    { 0, 0x422, offsetof(PathFollower, bodyObject) },
    { 2, 0x428, offsetof(PathFollower, frontBeam) },
    { 2, 0x429, offsetof(PathFollower, rearBeam) },
    { 2, 0x42A, offsetof(PathFollower, walkerGraph) },
    { 2, 0x42B, offsetof(PathFollower, contactMesh) },
    { 0x22, 0x423, offsetof(PathFollower, nitroEffect) },
    { 0x20, 0x424, offsetof(PathFollower, firstEmitter) },
    { 0x20, 0x425, offsetof(PathFollower, secondEmitter) }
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
void DestroyOutputBuffer(OutputBuffer* self, s32 flags)
{
    FlushOutputBuffer(self);
    if (flags & 1) FreeObjectMemory(self);
}

// Appends size bytes to an output buffer: straight into its target memory when it has one (up to
// its capacity), otherwise into its 0x400-byte staging area, flushing each time that fills. Gives
// back the count taken.
s32 AppendToOutputBuffer(OutputBuffer* self, void* src, s32 size)
{
    s32 length = size;
    s32 done = 0;

    // Into target memory: only what still fits. (A bug: the room left is subtracted from the
    // length where clamping the length to it was meant.)
    if (self->target != 0 && self->capacity != 0 && length != 0) {
        s32 room = self->capacity - self->used;
        if (room < length) {
            length -= room;
        }
    }
    if (length == 0) {
        return 0;
    }
    if (self->target != 0) {
        CopyMemory(self->target + self->used, src, length);
        self->used += length;
        done = length;
    } else if (length > 0) {
        // Into the staging area, written out each time it fills.
        do {
            s32 room = OUTPUT_BUFFER_STAGING_SIZE - self->pending;
            s32 left = length - done;
            s32 take = (room < left) ? room : left;
            if (take != 0) {
                CopyMemory(self->buf + self->pending, (u8*)src + done, take);
                done += take;
                self->pending += take;
            }
            if (self->pending == OUTPUT_BUFFER_STAGING_SIZE) {
                FlushOutputBuffer(self);
            }
        } while (done < length);
    }
    self->count += done;
    return length;
}

// Writes the pending staged bytes out: to the debug print in 0x80-byte pieces when the buffer has
// no file handle, otherwise to its file; does nothing when it writes to a target memory.
void FlushOutputBuffer(OutputBuffer* self)
{
    u8 piece[0x90];
    s32 done;
    u8* read;
    s32 chunk;
    s32 left;

    if (self->pending == 0) {
        return;
    }
    if (self->targetWord != 0) {
        return;
    }
    // With no file, print in pieces of at most 0x80 bytes, each made a string.
    if (self->handle < 0) {
        read = self->buf;
        for (done = 0; done < self->pending; done += chunk) {
            left = self->pending - done;
            chunk = OUTPUT_BUFFER_PRINT_PIECE;
            if (left < OUTPUT_BUFFER_PRINT_PIECE) {
                chunk = left;
            }
            CopyMemory(piece, read, chunk);
            read += chunk;
            piece[chunk] = 0;
            PrintBuffered("%s", piece);
        }
    } else {
        WriteFile(self->handle, self->buf, self->pending);
    }
    self->pending = 0;
}

// Initializes the switched collider and sets the follower's defaults (wheel radius 50, max speed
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
    (*(Quad16*)&self->paceBlendCurve) = *(Quad16*)g_pathFollowerDefaultPaceBlendCurve;
    CopyMemory(self->blendEnds, g_pathFollowerDefaultBlendEnds, sizeof(g_pathFollowerDefaultBlendEnds));
    ResetPathFollower(self);
}

// Starts a path follower: links its objects, creates its state walker, starts three looping
// sounds (engine, second engine, slide) with ids picked by the world's sound bank, finds its
// partner object (id 7), for kind 1 resets two tally captions and tells the objects of mode
// 0x426, notes the wheels' rest positions and resets it.
void StartPathFollower(PathFollower* self)
{
    BaseObject* listeners[16];
    s32 engineBSound;
    s32 engineASound;
    s32 slideSound;
    StartPlacedObject(self);
    ResolveObjectLinks(self, 0x14, g_pathFollowerLinks);
    // Face along its placed forward axis
    self->targetHeading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    if (self->walkerGraph != 0) {
        StateWalker* walker = CreateStateWalker((StateGraph*)self->walkerGraph, self, -1, 0);
        self->walker = walker;
        SetStateWalkerTarget(walker, self->kind == 1 ? 0x484 : 0x384);
    }
    // The engine and slide loops of the level's sound bank (the first engine's by `enabled`),
    // each at a slightly different pitch; the banks share the code that starts them.
    switch (g_currentWorld->soundBank) {
    case 3:
        engineBSound = self->enabled ? 0x1D2 : 0x1AD;
        engineASound = 0x1BB;
        slideSound = 0x1AF;
        goto startSounds;
    case 5:
        engineBSound = self->enabled ? 0x2A6 : 0x280;
        engineASound = 0x27F;
        slideSound = 0x27D;
        goto startSounds;
    case 6:
        engineBSound = self->enabled ? 0x2DE : 0x2DC;
        engineASound = 0x2DB;
        slideSound = 0x2DD;
    startSounds:
        StartSoundEffect(engineBSound, (PlayingSound**)self->engineSoundB, self, 0, 6000.0f, 1000.0f, 1.0f, 0.0f, 0.5f, 0, 0);
        StartSoundEffect(engineASound, (PlayingSound**)self->engineSoundA, self, 0, 6000.0f, 1000.0f, 1.0f, 0.0f, 0.5f, 0, 0);
        StartSoundEffect(slideSound, (PlayingSound**)self->slideSound, self, 0, 6000.0f, 1000.0f, 1.0f, 0.0f, 0.5f, 0, 0);
        {
            f32 pitchOffset = RandomFloatInRange(-0.1f, 0.1f);
            self->slidePitchOffset = self->engineBPitchOffset = self->engineAPitchOffset = self->spareSoundPitchOffset = pitchOffset;
        }
        break;
    default:
        break;
    }
    // Its partner, the object of id OBJECT_ID_PARTNER in its nearest group level, which it can
    // reach within 200
    {
        void* partner = FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, OBJECT_ID_PARTNER, self);
        if (partner != 0) {
            self->data.pickupReachRadius = 200.0f;
            self->partner = (Agent*)partner;
            self->data.pickupReachObject = (PlacedObject*)partner;
        }
    }
    // Kind 1 counts on the tally captions and hears the objects of mode 0x426.
    if (self->kind == 1) {
        s32 count = GatherObjectsByMode(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD, 0x426, 0, 0x10, listeners);
        for (s32 i = 0; i < count; i++) {
            listeners[i]->desc->addListener(listeners[i], self);
        }
        // Each caption counts its own value, from 0
        CounterCaption* firstCaption = &g_firstTallyCaption;
        CounterCaption* secondCaption = &g_secondTallyCaption;
        ((U32P*)&firstCaption->own)->v = 0;
        ((U32P*)&secondCaption->own)->v = 0;
        firstCaption->target = &firstCaption->own;
        secondCaption->target = &secondCaption->own;
    }
    // Note where each wheel was placed
    for (s32 i = 0; i < 4; i++) {
        FollowerObjectSlot* wheel = &self->wheels[i];
        wheel->placedPos = wheel->obj->pos;
    }
    ResetPathFollower(self);
}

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
    if (g_gameClock.time - self->uprightTime > g_uprightSteerDelay && g_gameClock.time - self->pushedTime > g_uprightRampTime) {
        Mat3 upright;
        RotateMatrixUpright(&self->rot, 0, &upright);
        SteerColliderTowardRotation(self, &upright, (f32*)&g_uprightPull, 0, 0, dt);
    }
    // Each wheel in contact pushes like a suspension strut along its axis: a damping term on the
    // closing speed and a spring term on the compression, each scaled by curves of the compression.
    f32 supportForce = 0.0f;
    u32 i;
    FollowerObjectSlot* wheel;
    for (i = 0; i < 4; i++) {
        wheel = &self->wheels[i];
        if (wheel->contactStamp != self->contactStamp) {
            continue;
        }
        Vec4 wheelTop;
        Vec4 wheelRest;
        Vec4 dir;
        Vec4 motion;
        Vec4 force;
        Vec4 torque;
        Vec4 accel;
        Vec4 spin;
        // The strut: from the wheel's rest point (lowered by its radius) to its top, in the world
        s32 front = (s32)i < 2;
        wheelTop = wheel->startPoint->pos;
        wheelTop.z -= front ? self->frontWheelRadius : self->rearWheelRadius;
        TransformPointBetweenFrames(self, 0, &wheelTop, &wheelTop);
        wheelRest = wheel->obj->initialPos;
        wheelRest.z -= front ? self->frontWheelRadius : self->rearWheelRadius;
        TransformPointBetweenFrames(self, 0, &wheelRest, &wheelRest);
        Vu0::Q(dir) = Vu0::Sub(Vu0::Q(wheelTop), Vu0::Q(wheelRest));
        f32 strutLength = NormalizeInto(dir, dir);
        // The contact's sideways slip feeds the wheel's second emitter (skid effects)
        ComputeObjectMotionInFrame(self, 0, &wheel->contactPoint, &motion, 0, 0, 0);
        u128 axis = Vu0::Q(wheel->contactDirection);
        u128 side = Vu0::Sub(Vu0::Q(motion), Vu0::MulX(axis, Vu0::Dot(Vu0::Q(motion), axis)));
        f32 slip = Vu0::ToFloatMoved(Vu0::Length(side));
        wheel->secondEmitterOwed += ((ValueRange*)g_wheelSlipRange)->Clamp(((QuadraticCurve*)g_wheelSlipCurve)->Eval(slip)) * dt;
        // How far along the strut the contact is, 0 to 1
        f32 compressionRaw = Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Q(wheel->contactPoint), Vu0::Q(wheelRest)), Vu0::Q(dir))) / strutLength;
        f32 compression = ClampFloat(compressionRaw, 0.0f, 1.0f);
        f32 push = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(wheel->contactVelocity), Vu0::Q(motion)), Vu0::Q(dir)))
                       * (g_suspensionDampingCurve[0] + compression * (g_suspensionDampingCurve[1] + compression * g_suspensionDampingCurve[2])) * g_suspensionDampingGain
                 + Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(wheel->contactPoint), Vu0::Q(wheelRest)), Vu0::Q(dir)))
                       * (g_suspensionSpringCurve[0] + compression * (g_suspensionSpringCurve[1] + compression * g_suspensionSpringCurve[2])) * g_suspensionSpringGain;
        if (push < 0.0f) {
            continue;
        }
        // The push as a force at the contact: its linear part and its turning part
        f32 mass = self->mass;
        push *= mass;
        Vu0::Q(force) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(push));
        Vu0::Q(torque) = Vu0::Cross(Vu0::Sub(Vu0::Q(wheel->contactPoint), Vu0::Q(self->worldPos)), Vu0::Q(force));
        Vu0::Set(accel, Vu0::DivX(Vu0::Q(force), Vu0::Scalar(mass)));
        ApplyColliderInverseInertia(self, &torque, &spin);
        AddColliderForce(self, &accel);
        AddColliderTorque(self, &spin);
        supportForce += Vu0::ToFloat(Vu0::Dot(Vu0::Q(force), Vu0::Q(self->rot.r[2])));
    }
    // No wheel touches: in the air, level out with a turn rate that grows with the air time
    if (supportForce == 0.0f) {
        f32 airTime = (g_gameClock.time - self->pushedTime) / g_uprightRampTime;
        f32 airSteer = g_unitRange.Clamp(((QuadraticCurve*)g_airSteerCurve)->Eval(airTime));
        Vec4 turn;
        StoreScaledQuadword(&turn, airSteer, g_airSteerTurn);
        SteerColliderTowardRotation(self, 0, 0, &g_zeroVector, (f32*)&turn, dt);
    }
    // The drive: the support force as a fraction of full load
    self->drive = ClampFloat(supportForce / (self->mass * g_driveForceFull), 0.0f, 1.0f);
    f32 grip = self->activeZone != 0 ? self->activeZone->grip : self->grip;
    // For g_nitroBoostTime after a nitro the traction limit is raised (and the lean below follows
    // the same progress).
    f32 boost = (g_gameClock.time - self->nitroTime) / g_nitroBoostTime;
    f32 gripLimit = g_gripLimitCap <? grip * supportForce / self->mass;
    f32 gripScale = ((ValueRange*)g_nitroGripRange)->Clamp(((QuadraticCurve*)g_nitroGripCurve)->Eval(boost));
    if (1.0f < self->pace) {
        gripScale *= self->pace * self->pace;
    }
    gripLimit *= gripScale;
    // Its velocity at the end of the frame, in its own frame (x forward)
    Vec4 nextVelocity;
    Vu0::Q(nextVelocity) = Vu0::MulAddX(Vu0::Vec::Of(self->velocity), Vu0::Vec::Of(self->acceleration), Vu0::Vec::ScalarInGpr(dt)).q;
    Vec4 localVelocity;
    Vu0::Q(localVelocity) = Vu0::RotateTransposed(self->rot, Vu0::Q(nextVelocity));
    // Steering: a yaw torque toward the turn the steering angle asks for at this speed, at most
    // what the grip allows; the grip it uses is taken from what is left for acceleration
    f32 wheelbase = self->wheels[0].obj->initialPos.x - self->wheels[2].obj->initialPos.x;
    f32 steerFactor = ClampFloat(self->targetSpeed / self->maxSpeed, 0.0f, 1.0f);
    steerFactor *= g_unitRange.Clamp(((QuadraticCurve*)g_steerSpeedCurve)->Eval(localVelocity.x / self->maxSpeed));
    f32 yaw = (localVelocity.x <? g_steerSpeedCap) * self->steerAngle;
    f32 steerRate = steerFactor * self->steerAngle;
    Vec4 localSpin;
    Vu0::Q(localSpin) = Vu0::RotateTransposed(self->rot, Vu0::Q(self->angularVelocity));
    f32 torqueArm = self->mass * __builtin_fabsf(self->wheels[0].obj->initialPos.x) / self->inertia.r[2].z;
    Vec4 localTorque;
    localTorque.x = localTorque.y = 0.0f;
    f32 torqueZ = ClampToMagnitude((yaw / wheelbase + steerRate * g_steerRateGain - localSpin.z) / dt, torqueArm * gripLimit);
    localTorque.z = torqueZ;
    f32 yawGripUsed = torqueZ / torqueArm;
    Vec4 worldTorque;
    Vu0::Q(worldTorque) = Vu0::Rotate(self->rot, Vu0::Q(localTorque));
    gripLimit -= __builtin_fabsf(yawGripUsed);
    AddColliderTorque(self, &worldTorque);
    // Speed: lean into a nitro (above 1, a share of top speed), else the target speed scaled by
    // how well it faces the target heading, turned by this frame's spin
    f32 lean = ((ValueRange*)g_leanRange)->Clamp(((QuadraticCurve*)g_leanCurve)->Eval(boost)) * self->pace;
    f32 tilt = (g_leanRange[1] <? lean) / self->pace;
    Vec4 heading;
    ComputePolarOffset((Vec3*)&heading, self->targetHeading, 1.0f, 0.0f);
    f32 alignFactor = ((ValueRange*)g_headingAlignRange)->Limit(((QuadraticCurve*)g_headingAlignCurve)->Eval(Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(heading), Vu0::Q(self->rot.r[0])))));
    Vec4 wantedVelocity;
    Mat3 turnThisFrame;
    BuildAxisAngleMatrix(&g_unitZVector, (localSpin.z + localTorque.z * (dt * 0.5f)) * dt, &turnThisFrame);
    f32 speed;
    if (1.0f < tilt) {
        speed = tilt * self->maxSpeed;
    } else {
        speed = tilt * alignFactor * self->targetSpeed;
    }
    Vu0::Q(wantedVelocity) = Vu0::FromFloats(speed, 0.0f, 0.0f);
    Vu0::Q(wantedVelocity) = Vu0::RotateUntied(turnThisFrame, Vu0::Q(wantedVelocity));
    // The acceleration toward it, within the grip left (or the nitro's floor); kind 0 ramps its
    // forward part toward the target speed
    f32 maxAccel = ((ValueRange*)g_maxAccelRange)->Limit(((QuadraticCurve*)g_maxAccelCurve)->Eval(boost));
    Vec4 delta;
    Vec4 worldAccel;
    Vec4 localAccel;
    Vu0::Q(delta) = Vu0::DivX(Vu0::Sub(Vu0::Vec::Of(wantedVelocity), Vu0::Vec::Of(localVelocity)), Vu0::Vec::ScalarInGpr(dt)).q;
    delta.z = 0.0f;
    ClampVectorLength(&delta, &localAccel, gripLimit >? maxAccel);
    if (self->targetSpeed != 0.0f && self->kind == 0) {
        f32 rampAccel;
        if (localVelocity.x < self->targetSpeed) {
            ApproachValueWithRamp(localVelocity.x, self->targetSpeed, dt, (RampProfile*)g_speedRampBelow, &rampAccel);
            localAccel.x = (rampAccel >? maxAccel) <? localAccel.x;
        } else {
            ApproachValueWithRamp(localVelocity.x, self->targetSpeed, dt, (RampProfile*)g_speedRampAbove, &rampAccel);
            localAccel.x = rampAccel >? localAccel.x;
        }
    }
    Vu0::Q(worldAccel) = Vu0::Rotate(self->rot, Vu0::Q(localAccel));
    AddColliderForce(self, &worldAccel);
    // Wheels in contact spin up their first emitter by how hard it accelerates
    for (i = 0; i < 4; i++) {
        wheel = &self->wheels[i];
        if (wheel->contactStamp == self->contactStamp) {
            f32 spinAmount = ((ValueRange*)g_wheelSpinRange)->Limit(((QuadraticCurve*)g_wheelSpinCurve)->Eval(Vu0::ToFloat(Vu0::Length(Vu0::Q(delta))) * dt));
            wheel->firstEmitterOwed += spinAmount * g_gameClock.dt;
        }
    }
    // The force acts below the center of mass: its pitching torque
    Vec4 leverTorque;
    Vu0::Q(leverTorque) = Vu0::Cross(Vu0::MulX(Vu0::Q(self->rot.r[2]), Vu0::ScalarAt(g_forceLeverDrop)), Vu0::MulX(Vu0::Q(worldAccel), Vu0::ScalarAt(self->mass)));
    ApplyColliderInverseInertia(self, &leverTorque, &worldTorque);
    AddColliderTorque(self, &worldTorque);
}

// Gives x if it is outside all the spans; otherwise the end of a span that is nearest to x and
// itself outside all of them (FLT_MAX when there is none).
f32 FindNearestValueOutsideSpans(s32 count, ValueRange* spans, f32 x)
{
    if (IsInsideAnyRange(count, spans, x) == 0) {
        return x;
    }
    // Inside a span: the closest span end that no other span covers.
    f32 bestDistance = F32_MAX;
    f32 best = bestDistance;
    for (s32 i = 0; i < count; i++) {
        ValueRange* span = &spans[i];
        f32 distance = __builtin_fabsf(x - span->lo);
        if (distance < bestDistance && IsInsideAnyRange(count, spans, span->lo) == 0) {
            best = span->lo;
            bestDistance = distance;
        }
        distance = __builtin_fabsf(x - span->hi);
        if (distance < bestDistance && IsInsideAnyRange(count, spans, span->hi) == 0) {
            best = span->hi;
            bestDistance = distance;
        }
    }
    return best;
}

// For followers the player does not control: eases the pace toward a target and, when the change
// time has come, picks a new target from a curve of the lap and marker number (kept within the
// follower's pace range, with a little random variation) and the next change time.
void UpdatePathFollowerPace(PathFollower* self)
{
    if (self != GetActiveSwitchedCollider()) {
        self->pace = ApproachValueWithRamp(self->pace, self->paceTarget, g_gameClock.dt, (RampProfile*)g_paceRamp, 0);
        // Time for a new pace: from the race's progress (laps and markers), within the
        // follower's range, give or take a little.
        if (!(g_gameClock.time < self->paceChangeTime)) {
            // Progress: a tenth per marker passed, three markers a lap, 0 to 1
            s32 markersPassed = 3 * (self->lap - 1) + self->currentMarker->index;
            f32 progress = ClampFloat((f32)markersPassed * 0.1f, 0.0f, 1.0f);
            self->paceTarget = ClampFloat(((QuadraticCurve*)&self->paceCurveA)->Eval(progress), self->paceMin, self->paceMax);
            self->paceTarget += RandomFloatInRange(-0.05f, 0.05f);
            self->paceChangeTime = g_gameClock.time + RandomFloatInRange(g_paceChangeInterval[0], g_paceChangeInterval[1]);
        }
    }
}

// The signed difference to minus from on a loop of the given length, wrapped to within half the
// loop either way.
f32 GetWrappedDifference(f32 loopLength, f32 to, f32 from)
{
    f32 difference = to - from;
    if (loopLength * 0.5f < difference)
        difference = difference - loopLength;
    else if (difference < loopLength * -0.5f)
        difference = difference + loopLength;
    return difference;
}

// Whether self is ahead of other along the path: compares laps first, then the current marker
// index, then the distance along the path (wrapped over the path length).
s32 IsPathFollowerAhead(PathFollower* self, PathFollower* other)
{
    s32 lead = self->lap - other->lap;
    if (lead > 0) return 1;
    if (lead < 0) return 0;
    lead = self->currentMarker->index - other->currentMarker->index;
    if (lead > 0) return 1;
    if (lead < 0) return 0;
    return 0.0f < GetWrappedDifference(self->pathLength, self->pathDistance, other->pathDistance);
}

// Chooses the side offset the follower aims for on its path: collects the lateral spans occupied
// by the other followers on the same path that are not ahead (and the two outside the side
// limit), takes a look-ahead point of the curve, and moves the target to the nearest free value
// outside those spans. Gives the count of nearby followers in *nearby.
void AdvancePathFollowerAlongPath(PathFollower* self, s32* nearby)
{
    PathFollower* followers[16];
    ValueRange spans[16];
    Vec4 pathPoint;
    Vec4 tangent;
    Vec4 sideDir;
    Vec4 leftEnd;
    Vec4 rightEnd;
    Vec4 sidePathPoint;
    // Keep clear of the followers behind on the same path, each by a width that shrinks with its
    // distance; the two spans past the side limits keep it on the track.
    s32 followerCount = GatherObjectsById(self->world, OBJECT_SEARCH_WORLD, CLASS_PATH_FOLLOWER, 0, 0x10, followers);
    s32 count = 0;
    s32 spanCount = 0;
    for (s32 i = 0; i < followerCount; i++) {
        PathFollower* other = followers[i];
        if (other == self) {
            continue;
        }
        if (other->path != self->path) {
            continue;
        }
        if (IsPathFollowerAhead(self, other)) {
            continue;
        }
        count++;
        f32 distance = WrapModulo(other->pathDistance - self->pathDistance, other->pathLength);
        f32 halfWidth = ((ValueRange*)g_avoidSpanRange)->Limit(((QuadraticCurve*)g_avoidSpanCurve)->Eval(distance));
        if (halfWidth <= 0.0f) {
            continue;
        }
        ValueRange* span = &spans[spanCount++];
        span->lo = other->sideOffset - halfWidth;
        span->hi = other->sideOffset + halfWidth;
    }
    *nearby = count;
    ValueRange* span = &spans[spanCount++];
    span->lo = -1e6f;
    span->hi = -self->sideLimit;
    span = &spans[spanCount++];
    span->lo = self->sideLimit;
    span->hi = 1e6f;
    // The racing line: where the side path crosses the track a little ahead, eased toward.
    PathCurve* curve = self->path->curve;
    curve->vt->timeAtLength(curve, self->pathDistance + g_pathLookAhead);
    curve = self->path->curve;
    if (curve->vt->sampleAtLength) {
        curve->vt->sampleAtLength(curve, self->pathDistance + g_pathLookAhead, &pathPoint, &tangent);
    }
    u128 side = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(tangent));
    Vu0::Q(sideDir) = Vu0::DivX(side, Vu0::Length(side));
    Vu0::Q(leftEnd) = Vu0::MulAddX(Vu0::Q(pathPoint), Vu0::Q(sideDir), Vu0::ScalarAt(g_lateralOffsetRange.lo));
    Vu0::Q(rightEnd) = Vu0::MulAddX(Vu0::Q(pathPoint), Vu0::Q(sideDir), Vu0::ScalarAt(g_lateralOffsetRange.hi));
    FindPathCurveNearestTime(self->sidePath->curve, &leftEnd, &rightEnd, &sidePathPoint, 0, &self->sidePathTime, 0, self->sidePathTime);
    f32 lineOffset = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Sub(Vu0::Q(sidePathPoint), Vu0::Q(pathPoint)), Vu0::Q(sideDir)));
    f32 wanted = ApproachValueWithRamp(self->sideTarget, lineOffset, g_gameClock.dt, (RampProfile*)g_lateralOffsetRamp, 0);
    f32 best = FindNearestValueOutsideSpans(spanCount, spans, wanted);
    // Take the nearest free side offset, without jumping past a blocked span on the way.
    if (!IsInsideRange(&g_lateralOffsetRange, best)) {
        best = wanted;
    } else if (spanCount > 0) {
        f32 current = self->sideOffset;
        ValueRange* blocker = spans;
        s32 left = spanCount;
        do {
            if (current < best && current < blocker->lo && blocker->lo < best) {
                best = blocker->lo;
            } else if (best < current && blocker->hi < current && best < blocker->lo) {
                best = blocker->hi;
            }
            blocker++;
            left--;
        } while (left != 0);
    }
    self->sideTarget = best;
}

// Works out where the follower should head: a point a fixed distance ahead on the path, shifted
// sideways by the side target, gives the target heading; the target speed is the pace times the
// top speed, capped by a limit object and by the curvature at a probe ahead (sharper turns give a
// lower speed).
void ComputePathFollowerHeadingTarget(PathFollower* self)
{
    Vec4 pathPoint;
    Vec4 tangent;
    Vec4 side;
    Vec4 toAim;
    Vec4 probeTangent;
    if (self->path != 0) {
        PathCurve* curve = self->path->curve;
        if (curve->vt->sampleAtLength != 0) {
            curve->vt->sampleAtLength(curve, self->pathDistance + g_pathLookAhead, &pathPoint, &tangent);
        }
        // Head for the look-ahead point, shifted to the chosen side offset.
        u128 base = Vu0::Q(pathPoint);
        u128 sideRaw = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(tangent));
        u128 offset = Vu0::FromFloatAt(self->sideTarget);
        Vu0::Q(side) = Vu0::DivX(sideRaw, Vu0::Length(sideRaw));
        Vu0::Set(probeTangent, offset);
        u128 aimPoint = Vu0::MulAddX(base, Vu0::Q(side), offset);
        Vu0::Q(toAim) = Vu0::Sub(aimPoint, Vu0::Q(self->pos));
        Vu0::Q(pathPoint) = aimPoint;
        self->targetHeading = ArctangentOfRatio(toAim.y, toAim.x);
        // The path's direction further ahead, to measure the bend
        curve = self->path->curve;
        if (curve->vt->sampleAtLength != 0) {
            curve->vt->sampleAtLength(curve, self->pathDistance + g_pathLookAhead + g_turnProbeLength, 0, &probeTangent);
        }
        // Speed: the pace's share of the top speed, capped by the zone and by the bend ahead.
        f32 bendAngle = ComputeAngleBetweenVectors(&tangent, &probeTangent, 0);
        self->targetSpeed = self->pace * self->maxSpeed;
        PathEmitters* zone = self->activeZone;
        if (zone != 0) {
            self->targetSpeed = zone->maxSpeed <? self->targetSpeed;
        }
        // The cornering speed: sqrt(factor * radius * grip * gravity), radius = length / angle
        if (0.0f < bendAngle) {
            f32 cornerSpeed = Fpu::Sqrt(g_cornerSpeedFactor[0] * (g_turnProbeLength / bendAngle) * self->grip * -self->gravity.z);
            if (cornerSpeed < self->targetSpeed) {
                self->targetSpeed = cornerSpeed;
            }
        }
    }
}

// Steers the follower toward its target heading: eases the steering angle toward a clamped
// fraction of the heading error (using the frame time), then sets each wheel's turn rate to the
// target speed over its wheel radius (front two, rear two).
void SteerPathFollower(PathFollower* self)
{
    f32 heading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    f32 headingError = WrapAngle(self->targetHeading - heading);
    f32 wantedAngle = ClampToMagnitude(g_steerAngleGain * headingError, g_steerAngleLimit);
    self->steerAngle = ApproachAngleWithRamp(self->steerAngle, wantedAngle, g_frameDt, g_steerAngleRamp, 0);
    for (u32 i = 0; i < 4; i++) {
        FollowerObjectSlot* wheel = &self->wheels[i];
        if ((s32)i < 2) {
            wheel->turnRate = self->targetSpeed / self->frontWheelRadius;
        } else {
            wheel->turnRate = self->targetSpeed / self->rearWheelRadius;
        }
    }
}
