// SPDX-License-Identifier: CC0-1.0
// Sly's hits and his contacts with liquid: the red pulse of a Lucky Charm's protection and the
// effect rings, how far a hit has gone, the recovery from it, and falling in water, floating in it
// and the splashes his hands, feet and cane make.
#include "common.h"
#include "oscillator.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "player_state.h"
#include "deferred_request.h"
#include "draw_requests.h"
#include "effect.h"
#include "controllable.h"
#include "game_progress.h"
#include "class_id.h"
#include "placed_object.h"
#include "functions/collider.h"
#include "functions/game_progress.h"
#include "functions/draw_requests.h"
#include "functions/heap.h"
#include "functions/oscillator.h"
#include "functions/player_contact.h"
#include "functions/explosive_hat.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_hurt.h"
#include "functions/controllable.h"
#include "functions/math_helpers.h"
#include "functions/liquid_volume.h"
#include "functions/switch.h"
#include "functions/cosine.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "liquid_volume.h"
#include "effect_spawner.h"
#include "camera.h"
#include "object_message.h"
#include "scalar_math.h"

// The charm's pulse: its strength over its fade, times that of a wave of CHARM_PULSE_RATE radians a
// second, blends his outline toward CHARM_PULSE_COLOR.
#define CHARM_PULSE_COLOR 0x800000A0
#define CHARM_PULSE_RATE 10.0f
PaddedQuadratic g_charmPulseFadeCurve = { { 1.0f, 0.0f, -0.75f } };
PaddedQuadratic g_charmPulseWaveCurve = { { 0.7f, 0.3f, 0.0f } };
f32 g_hitRecoverHopSpeed = 650.0f;
f32 g_waterProbeTop = 100.0f;
f32 g_waterProbeBottom = -100.0f;
f32 g_waterChestHeight = 50.0f;
f32 g_swimDrag = -10.0f;
RampProfile g_swimSurfaceRamp = { 250.0f, 0.0f, 1.0f, 4500.0f };

// The least wavelength of a liquid's waves that moves its surface under him.
#define WATER_WAVE_MIN_LENGTH 50.0f

// Queues the ring of a shocked, burned or electrically rolling Sly, drawn with the translucent
// objects, and pulses his outline red while a Lucky Charm protects him.
void QueuePlayerEffectRingDraw(Player* self, Camera* camera, FadedTransform* transform)
{
    s32 subState = self->subState;
    if (subState >= PLAYER_SUBSTATE_HURT_SHOCKED
        && (subState <= PLAYER_SUBSTATE_HURT_BURNED
            || (subState == PLAYER_SUBSTATE_ROLL && (GetUsableVaultRewards() & VAULT_REWARD_ELECTRIC_ROLL)))) {
        DeferredRequest draw;
        FillMemory(&draw, 0, sizeof(draw));
        draw.depth = Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(camera->position)), Vu0::Q(camera->forward)));
        draw.group = DRAW_GROUP_TRANSLUCENT;
        draw.player = self;
        switch (self->subState) {
        case PLAYER_SUBSTATE_ROLL:
            draw.callback = DrawPlayerElectricRollRing;
            break;
        case PLAYER_SUBSTATE_HURT_SHOCKED:
            draw.callback = DrawPlayerShockRing;
            break;
        case PLAYER_SUBSTATE_HURT_BURNED:
            draw.callback = DrawPlayerBurnRing;
            break;
        }
        QueueDeferredRequest(&draw);
    }
    Rgba outline;
    AlignedRgba pulseColor;
    pulseColor.word = CHARM_PULSE_COLOR;
    if (self->pulseActive) {
        f32 fade;
        if (self->state != PLAYER_STATE_HURT) {
            fade = (g_gameClock.time - self->pulseFadeStart) / self->pulseFadeDuration;
        } else {
            fade = 0.0f;
        }
        f32 wave = Cosine((g_gameClock.time - self->pulseStartTime) * CHARM_PULSE_RATE);
        f32 fadeWeight = ClampBetween(g_charmPulseFadeCurve.Eval(fade), g_unitRange.lo, g_unitRange.hi);
        f32 waveWeight = ClampBetween(g_charmPulseWaveCurve.Eval(wave), g_unitRange.lo, g_unitRange.hi);
        f32 pulse = fadeWeight * waveWeight;
        f32 rest = 1.0f - pulse;
        outline.r = (u8)(rest * g_defaultOutlineColor.r + pulse * pulseColor.r);
        outline.g = (u8)(rest * g_defaultOutlineColor.g + pulse * pulseColor.g);
        outline.b = (u8)(rest * g_defaultOutlineColor.b + pulse * pulseColor.b);
        outline.a = g_defaultOutlineColor.a;
    } else {
        outline = g_defaultOutlineColor;
    }
    SetObjectTreeOutlineColor(self, outline.word);
}

// Sly counts as hurt also while a Lucky Charm protects him.
s32 GetPlayerHitPhase(Player* self)
{
    if (self->state != PLAYER_STATE_HURT) {
        return self->pulseActive ? HIT_PHASE_HURT : HIT_PHASE_NONE;
    }
    if (self->subState < PLAYER_SUBSTATE_DEATH_KNOCKED) {
        return HIT_PHASE_HURT;
    }
    return HIT_PHASE_DOWN;
}

// Ends a hit Sly survived: it takes his Lucky Charm if it counted, then does what the hit asks, or
// else he hops up out of it.
void RecoverPlayerFromHit(Player* self)
{
    if (self->hitCounted) {
        FinishControllableHit(self);
        self->hitCounted = 0;
    }
    if (self->lastHit.onPlayerHit) {
        void (*onHit)(void* context, Player* player) = self->lastHit.onPlayerHit;
        self->lastHit.onPlayerHit = NULL;
        onHit(self->lastHit.context, self);
    } else {
        Vec4 velocity = self->velocity;
        velocity.z = MaxF(g_hitRecoverHopSpeed, velocity.z);
        self->descriptor()->setVelocity(self, &velocity);
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_LAUNCHED);
    }
    self->airSteerSpeed = 0.0f;
    self->canDoubleJump = 0;
}

// Sly in a liquid volume deep enough to drown him: once he falls or wades in up to his chest it
// hits him with HIT_KIND_WATER, and the emitters on his hands, feet and cane splash as they cross
// its surface.
void UpdatePlayerWaterContact(Player* self)
{
    u32 inWater;
    if (self->liquidVolume && self->liquidVolume->drownsPlayer) {
        Vec4 chest;
        Vec4 moved;
        chest = self->worldPos;
        chest.z += g_waterChestHeight;
        if (self->subState == PLAYER_SUBSTATE_WATER_SURVIVE || self->subState == PLAYER_SUBSTATE_DEATH_DROWN) {
            chest.z -= 10.0f;
        }
        // The volume's faces do not move with its waves: take the wave back out of the point.
        if (self->liquidVolume->model.oscillatedParts) {
            ComputeOscillatorDisplacement(self->liquidVolume->model.oscillatedParts->oscillator,
                                          WATER_WAVE_MIN_LENGTH, &chest, NULL, &moved, NULL, NULL);
            Vu0::Q(chest) = Vu0::MulXSum(Vu0::Q(chest), Vu0::Scalar(2.0f), Vu0::Q(moved), Vu0::Scalar(-1.0f));
        }
        inWater = FindFaceTreeNodeForPoint(&chest, self->liquidVolume->tree.nodes) != 0;
    } else {
        inWater = 0;
    }
    if (inWater && (self->velocity.z < 0.0f
                    || !(self->state == PLAYER_STATE_AIR || self->subState == PLAYER_SUBSTATE_TOSSED_TO_SAFETY
                         || self->subState == PLAYER_SUBSTATE_KNOCKED_BACK))) {
        HitRequest hit;
        InitHitRequest(&hit, HIT_KIND_WATER, self->liquidVolume);
        if (self->liquidVolume->descriptor()->prepareHit(self->liquidVolume, NULL, &hit)) {
            self->descriptor()->applyHit(self, &hit);
        }
    }
    Vec4 surface;
    if (!inWater || !ProbeColliderSurfaceAtPlayer(self, self->liquidVolume, &surface)) {
        return;
    }
    f32 minInterval = 0.05f; // between two splashes of an emitter
    for (u32 i = 0; i < PLAYER_SPLASH_EMITTER_COUNT; i++) {
        SplashEmitter* splash = &self->splashEmitters[i];
        TriggeredEffect* emitter = splash->emitter;
        if (!emitter) {
            continue;
        }
        if (g_gameClock.time - splash->time < minInterval) {
            continue;
        }
        TriggeredEffect* members[TRIGGERED_EFFECT_GROUP_CAPACITY];
        s32 count;
        if (IsObjectOfKind(emitter, CLASS_TRIGGERED_EFFECT_GROUP)) {
            CopyMemory(members, ((TriggeredEffectGroup*)emitter)->members, sizeof(members));
            count = ((TriggeredEffectGroup*)emitter)->count;
        } else {
            members[0] = emitter;
            count = 1;
        }
        for (s32 j = 0; j < count; j++) {
            EffectSource* member = (EffectSource*)members[j];
            Vec4 now;
            Vec4 next;
            s32 crosses = 0;
            GetObjectWorldPosition(member, &now);
            next = member->pos;
            TransformStateAhead(emitter->parent, NULL, g_gameClock.dt, &next, NULL, NULL, NULL);
            if (surface.z <= now.z) {
                if (next.z <= surface.z) {
                    crosses = 1;
                }
            } else if (surface.z <= next.z) {
                crosses = 1;
            }
            if (crosses) {
                ObjectMessage message;
                message.point = now;
                message.point.z = surface.z;
                message.flags = SPAWN_MESSAGE_POINT;
                // Falling effects end at the liquid.
                SpawnSettings* settings = member->settings;
                if (settings->output.effectMode == SPAWN_EFFECT_MODE_EFFECTS
                    && settings->output.effects.kind == EFFECT_KIND_DROPLET) {
                    message.flags = SPAWN_MESSAGE_POINT | SPAWN_MESSAGE_LINKED_OBJECT;
                    message.linkedObject = self->liquidVolume;
                }
                member->desc->receiveMessage(member, &message);
                splash->time = g_gameClock.time;
            }
        }
    }
}

// Finds the point of a collider's surface straight above or below Sly, moved with its waves. Returns 0 when
// it has none between g_waterProbeTop above and g_waterProbeBottom below him.
s32 ProbeColliderSurfaceAtPlayer(Player* self, Collider* collider, Vec4* surface)
{
    Vec4 moved;
    Vec4 wave;
    Vec4 bottom;
    Vec4 top;
    ColliderSpan span;
    if (collider->model.oscillatedParts) {
        ComputeOscillatorDisplacement(collider->model.oscillatedParts->oscillator, WATER_WAVE_MIN_LENGTH,
                                      &self->worldPos, NULL, &moved, NULL, NULL);
        Vu0::Q(wave) = Vu0::Sub(Vu0::Q(moved), Vu0::Q(self->worldPos));
    } else {
        wave = g_zeroVector;
    }
    u128 still = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(wave));
    Vu0::Q(top) = still;
    Vu0::Q(bottom) = still;
    top.z += g_waterProbeTop;
    bottom.z += g_waterProbeBottom;
    if (!CollectFaceTreeSpans(collider->tree.nodes, &top, &bottom, NULL, 1, &span)) {
        return 0;
    }
    Vu0::Q(*surface) = Vu0::Add(Vu0::Q(span.point[0]), Vu0::Q(wave));
    return 1;
}

// What a liquid does to Sly in it: surviving or drowning, he floats up to his chest and drifts with
// the flow; otherwise he is buoyed like any collider, though launched or knocked back only once he
// falls.
void ApplyPlayerLiquidContact(Player* self, LiquidVolume* liquid, f32 dt)
{
    switch (self->subState) {
    case PLAYER_SUBSTATE_LAUNCHED:
    case PLAYER_SUBSTATE_KNOCKED_BACK:
        if (self->velocity.z < 0.0f) {
            ApplyColliderLiquidContact(self, liquid, dt);
        }
        return;
    case PLAYER_SUBSTATE_WATER_SURVIVE:
    case PLAYER_SUBSTATE_DEATH_DROWN: {
        Vec4 surface;
        Vec4 ownMotion;
        Vec4 flowVelocity;
        Vec4 flowSpin;
        Vec4 force;
        Vec4 drag;
        f32 riseSpeed;
        if (!ProbeColliderSurfaceAtPlayer(self, liquid, &surface)) {
            return;
        }
        Vu0::Q(ownMotion) = Vu0::Rotate(self->headingMatrix, Vu0::Q(self->headingVelocity));
        GetLiquidFlowAtPoint(liquid, &surface, &flowVelocity, &flowSpin);
        Vu0::Q(drag) = Vu0::LoadX(g_swimDrag);
        Vu0::Set(force, Vu0::MulX(Vu0::Sub(Vu0::Add(Vu0::Q(self->velocity), Vu0::Q(ownMotion)),
                                           Vu0::Q(flowVelocity)), Vu0::Q(drag)));
        ApproachValueLimitingAcceleration(self->worldPos.z + g_waterChestHeight, self->velocity.z - flowVelocity.z,
                                      surface.z, dt, &g_swimSurfaceRamp, &riseSpeed);
        force.z = MaxF((riseSpeed - self->velocity.z) / dt - self->gravity.z, force.z);
        AddColliderForce(self, &force);
        return;
    }
    }
    ApplyColliderLiquidContact(self, liquid, dt);
}
