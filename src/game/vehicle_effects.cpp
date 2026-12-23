// SPDX-License-Identifier: CC0-1.0
// More of the vehicle: the particles of its wheels, its nitros, its way past the race's markers, and the
// sounds of its engine and tires.
#include "common.h"
#include "game_clock.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "controllable.h"
#include "world.h"
#include "game_progress.h"
#include "value_range.h"
#include "object_finder.h"
#include "state_graph.h"
#include "effect_spawner.h"
#include "object_message.h"
#include "functions/game_clock.h"
#include "functions/signal_repeater.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/assist_controller.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/math_helpers.h"
#include "functions/effect_spawner.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "functions/vehicle.h"
#include "functions/world.h"
#include "scalar_math.h"
#include "state_walker.h"
#include "vehicle_race.h"

// The least speed at which a spinning wheel throws up particles.
#define WHEEL_PARTICLE_MIN_SPEED 500.0f
// The sound bank of the levels where they fly low.
#define WHEEL_PARTICLE_LOW_SOUND_BANK 3

// How many of the last places a race may be lost in with no more help the next time, unless it was lost in
// that place before.
#define RACE_ASSIST_PLACES 3

ValueRange g_wheelParticleRiseRange = { 0.4f, 0.8f };       // the angle they are thrown up at, in radians
ValueRange g_wheelParticleLowRiseRange = { 0.05f, 0.3f };
ValueRange g_wheelParticleSpreadRange = { 0.1f, 0.4f };     // the angle to the outer side
RampProfileHead g_engineSoundSpeedRamp = { 10.0f, 0.0f, 0.1f };
f32 g_engineSoundFullSpeed = 4000.0f;
PaddedQuadratic g_engineIdlePitchCurve = { { -0.5f, 0.7f, 0.0f } };
PaddedQuadratic g_engineIdleVolumeCurve = { { 1.0f, -0.5f, 0.0f } };
ValueRange g_engineIdleVolumeRange = { 0.0f, 1.0f };
PaddedQuadratic g_engineRevPitchCurve = { { -0.5f, 2.0f, 0.0f } };
PaddedQuadratic g_engineRevVolumeCurve = { { 0.5f, 4.0f, 0.0f } };
ValueRange g_engineRevVolumeRange = { 0.0f, 2.0f };
PaddedQuadratic g_engineSoundMixCurve = { { 1.0f, -0.6f, 0.0f } };
ValueRange g_engineSoundMixRange = { 0.25f, 1.0f };
f32 g_engineSoundBoost = 1.1f;
f32 g_tireSlideFullSpeed = 1000.0f;
PaddedQuadratic g_tireSlidePitchCurve = { { 0.5f, 0.25f, 0.0f } };
PaddedQuadratic g_tireSlideVolumeCurve = { { 0.0f, 2.0f, -1.0f } };
ValueRange g_tireSlideVolumeRange = { 0.0f, 1.0f };
PaddedQuadratic g_tireSlideGainCurve = { { 0.0f, 1.0f, 0.0f } };
ValueRange g_tireSlideGainRange = { 0.0f, 1.0f };
f32 g_tireSlideForwardFactor = 0.75f;

// Fades the nitro's effect out with the boost, and spawns the particles the wheels owe: those of a spinning wheel
// are thrown back from its rim, and those of a sliding one come up where it touches the ground.
void EmitVehicleWheelParticles(Vehicle* self)
{
    if (self->nitroEffect) {
        f32 boostFraction = (g_gameClock.time - self->nitroTime) / g_nitroBoostTime;
        self->nitroEffect->rateScale = g_unitRange.Clamp(g_nitroEffectFadeCurve.Eval(boostFraction));
        EffectSpawner* effect = self->nitroEffect;
        if (effect->rateScale == 0.0f) {
            effect->desc->removeFromParent(effect);
        }
    }
    SpawnFrame spawn;
    for (u32 i = 0; i < VEHICLE_WHEEL_COUNT; i++) {
        VehicleWheel* wheel = &self->wheels[i];
        if (wheel->spinParticlesOwed >= 1.0f) {
            if (self->targetSpeed > WHEEL_PARTICLE_MIN_SPEED) {
                Vec4 radiusOffset;
                Vec4 direction;
                Mat3 rotation;
                Mat3 spreadRotation;
                ValueRange* riseRange = (g_currentWorld->soundBank == WHEEL_PARTICLE_LOW_SOUND_BANK)
                    ? &g_wheelParticleLowRiseRange : &g_wheelParticleRiseRange;
                f32 rise = riseRange->Random();
                BuildAxisAngleMatrix(&g_unitYVector, rise, &rotation);
                ValueRange* spreadRange = &g_wheelParticleSpreadRange;
                f32 spread = spreadRange->Random();
                switch ((s32)i) {
                case VEHICLE_WHEEL_FRONT_RIGHT:
                    spread += self->steerAngle;
                    break;
                case VEHICLE_WHEEL_FRONT_LEFT:
                    spread = self->steerAngle - spread;
                    break;
                case VEHICLE_WHEEL_REAR_RIGHT:
                    break;
                case VEHICLE_WHEEL_REAR_LEFT:
                    spread = -spread;
                    break;
                }
                s32 isFront = (s32)i < VEHICLE_WHEEL_REAR_RIGHT;
                BuildAxisAngleMatrix(&g_unitZVector, spread, &spreadRotation);
                rotation = MulRotation(spreadRotation, rotation);
                TransformPointBetweenFrames(NULL, self, &wheel->contactPoint, &spawn.pos);
                // From the point of the rim that moves the way the particle flies
                if (isFront) {
                    Vu0::Q(radiusOffset) = Vu0::FromFloats(0.0f, 0.0f, self->frontWheelRadius);
                } else {
                    Vu0::Q(radiusOffset) = Vu0::FromFloats(0.0f, 0.0f, self->rearWheelRadius);
                }
                Vu0::Q(spawn.pos) = Vu0::Sub(Vu0::Add(Vu0::Q(spawn.pos), Vu0::Q(radiusOffset)),
                                             Vu0::Rotate(rotation, Vu0::Q(radiusOffset)));
                TransformDirectionBetweenFrames(NULL, self, &wheel->contactNormal, &direction);
                BuildBasisFromX(&direction, &spawn.rot);
                Vu0::Q(spawn.vel) = Vu0::FromFloats(-self->targetSpeed, 0.0f, 0.0f);
                Vu0::Q(spawn.vel) = Vu0::RotateXyz(rotation, Vu0::Q(spawn.vel));
                ObjectMessage emission;
                emission.flags = SPAWN_MESSAGE_FRAME | SPAWN_MESSAGE_COUNT;
                emission.count = (s32)wheel->spinParticlesOwed;
                emission.frame = &spawn;
                BaseObject* emitter = (self->activeZone) ? self->activeZone->spinEmitter : self->spinEmitter;
                // Bug: the spin of the frame is not set here, and changes the velocity of what spawns off its center.
                if (emitter) {
                    if (!emitter->parent) {
                        TransformStateToAncestorFrame(self, NULL, &spawn.pos, &spawn.rot, &spawn.vel, NULL);
                    }
                    emitter->desc->receiveMessage(emitter, &emission);
                }
            }
            wheel->spinParticlesOwed -= (f32)(s32)wheel->spinParticlesOwed;
        }
        if (wheel->skidParticlesOwed >= 1.0f) {
            Vec4 direction;
            ObjectMessage emission;
            FillMemory(&spawn, 0, sizeof(spawn));
            TransformPointBetweenFrames(NULL, self, &wheel->contactPoint, &spawn.pos);
            TransformDirectionBetweenFrames(NULL, self, &wheel->contactNormal, &direction);
            BuildBasisFromX(&direction, &spawn.rot);
            emission.flags = SPAWN_MESSAGE_FRAME | SPAWN_MESSAGE_COUNT;
            emission.count = (s32)wheel->skidParticlesOwed;
            emission.frame = &spawn;
            BaseObject* emitter = (self->activeZone) ? self->activeZone->skidEmitter : self->skidEmitter;
            // Bug: for an emitter without a parent the frame is not brought to the world, as it is for a spinning wheel.
            if (emitter) {
                emitter->desc->receiveMessage(emitter, &emission);
            }
            wheel->skidParticlesOwed -= (f32)emission.count;
        }
    }
}

void UseNitro(Vehicle* self)
{
    self->nitroTime = g_gameClock.time;
    self->nitros--;
    BaseObject* effect = self->nitroEffect;
    if (effect) {
        effect->desc->addToParent(effect);
    }
}

// Counts a race the player lost: records the place he was in, and raises the assist level by how far he got. The
// assist level stays as it is when the place is a good one that he had never reached before.
void RecordLostRace(Vehicle* self)
{
    f32 progress = (f32)((self->lap - 1) * RACE_MARKERS_PER_LAP + self->currentMarker->index) * RACE_PROGRESS_PER_MARKER;
    progress = ClampBetween(progress, 0.0f, 1.0f);
    // The level's record has a bit for each place reached, counted from the last one
    s32 placeMark = self->placeCount - self->place;
    s32 reachedBefore = 0;
    if (placeMark >= RACE_ASSIST_PLACES) {
        s32 bit = 1 << (placeMark & 7);
        reachedBefore = g_currentLevel->progressMarks[placeMark / 8] & bit;
    }
    if (placeMark < RACE_ASSIST_PLACES || reachedBefore) {
        RaiseAssistForFailure(&g_assistController, progress);
    }
    for (; placeMark >= 0; placeMark--) {
        LevelProgress* level = g_currentLevel;
        u8* marks = level->progressMarks;
        u8* byte = marks + placeMark / 8;
        s32 bit = 1 << (placeMark & 7);
        if ((*byte & bit) == 0) {
            *byte = (u8)(*byte | bit);
            level->progressMarkCount++;
        }
    }
}

// Follows the vehicle past the markers of the track. The lap markers count only in their order, and the end of the
// last lap decides the race. A zone holds while the vehicle is in it.
void UpdateVehicleMarkers(Vehicle* self, s32 aheadCount)
{
    for (s32 i = 0; i < self->markerCount; i++) {
        PathMarker* marker = &self->markers[i];
        s32 inside = IsPointInsideObjectShape(marker->item, &self->pos);
        if (inside == marker->inside) {
            continue;
        }
        s32 kind = marker->kind;
        marker->inside = inside;
        switch (kind) {
        case PATH_MARKER_KIND_LAP:
            if (inside != 0 && marker->next == self->currentMarker) {
                self->currentMarker = marker;
                if (marker == self->firstMarker) {
                    s32 lap = self->lap + 1;
                    self->lap = lap;
                    if (self->lapCount < lap) {
                        StateWalker* walker =
                            (StateWalker*)((StateGraph*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST,
                                                                            RACE_GRAPH_ID, self))->walkers.head;
                        s32 key;
                        GetStateWalkerDestinationKey(walker, &key);
                        if (self == GetActiveControllable()) {
                            self->lap = self->lapCount;
                        }
                        switch (key) {
                        case RACE_KEY_RACING:
                            if (self == GetActiveControllable()) {
                                SetStateWalkerTarget(walker, RACE_KEY_WON);
                                ResetAssist(&g_assistController);
                            } else {
                                SetStateWalkerTarget(walker, RACE_KEY_RIVAL_FINISHED);
                            }
                            break;
                        case RACE_KEY_RIVAL_FINISHED:
                            if (self == GetActiveControllable()) {
                                SetStateWalkerTarget(walker, RACE_KEY_LOST);
                                RecordLostRace(self);
                            }
                            break;
                        }
                    }
                }
            }
            break;
        case PATH_MARKER_KIND_ZONE:
            if (inside != 0) {
                self->activeZone = marker;
            } else {
                self->activeZone = NULL;
            }
            break;
        }
    }
}

// Sets the sound of the engine by how fast the vehicle drives, and that of the tires by how much they slide. With
// weight on the wheels the engine follows the vehicle's own speed; the less they carry, the more it follows the
// speed the vehicle wants.
void UpdateVehicleSound(Vehicle* self, f32 dt)
{
    if (!self->engineIdleSound) {
        return;
    }
    f32 targetFraction = self->targetSpeed / g_engineSoundFullSpeed;
    targetFraction = ClampBetween(targetFraction, 0.0f, 1.0f);
    self->soundSpeed = ApproachValueWithRamp(self->soundSpeed, targetFraction, dt, &g_engineSoundSpeedRamp, NULL);
    f32 rawFraction = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(self->velocity),
                                            Vu0::Vec::Of(self->worldRot.r[0]))) / g_engineSoundFullSpeed;
    f32 forwardFraction = ClampBetween(rawFraction, 0.0f, 1.0f);
    f32 mix = g_engineSoundMixRange.Limit(g_engineSoundMixCurve.Eval(self->wheelLoad));
    mix = (1.0f - mix) * forwardFraction + mix * g_engineSoundBoost * self->soundSpeed;
    SetSoundPitch(self->engineIdleSound, g_engineIdlePitchCurve.Eval(mix) + self->engineIdlePitchOffset);
    SetSoundVolume(self->engineIdleSound, g_engineIdleVolumeRange.Clamp(g_engineIdleVolumeCurve.Eval(mix)));
    SetSoundPitch(self->engineRevSound, g_engineRevPitchCurve.Eval(mix) + self->engineRevPitchOffset);
    SetSoundVolume(self->engineRevSound, g_engineRevVolumeRange.Clamp(g_engineRevVolumeCurve.Eval(mix)));
    Vec4 localVelocity;
    Vec4 drift;
    TransformDirectionBetweenFrames(NULL, self, &self->velocity, &localVelocity);
    Vu0::Q(drift) = Vu0::MulAddX(Vu0::Vec::Of(localVelocity), Vu0::Vec::Of(g_unitXVector),
                                 Vu0::Vec::Scalar(-self->targetSpeed)).q;
    drift.x *= g_tireSlideForwardFactor;
    f32 driftFraction = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(drift), Vu0::Q(drift)))) / g_tireSlideFullSpeed;
    f32 slide = ClampBetween(driftFraction, 0.0f, 1.0f);
    slide *= g_tireSlideGainRange.Clamp(g_tireSlideGainCurve.Eval(self->wheelLoad));
    SetSoundPitch(self->slideSound, g_tireSlidePitchCurve.Eval(slide) + self->slidePitchOffset);
    SetSoundVolume(self->slideSound, g_tireSlideVolumeRange.Clamp(g_tireSlideVolumeCurve.Eval(slide)));
}
