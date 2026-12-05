// SPDX-License-Identifier: CC0-1.0
// From 0x1D8E40 to 0x1D9AC8: five of class 0x19's helpers (the wheels' particles, the laps, the
// entry markers and the sound), called from UpdatePathFollower and ControlPathFollower in
// world.cpp but RecordPathFollowerProgress, which AdvancePathFollowerEntry and ActivatePauseMenuSelection call. Built at
// -mvu0-use-vf0-vf30 (config/cflags.tsv), a threshold of 94 for loop.c, where the files around
// it take the default (79).
// Evidence: AdvancePathFollowerEntry is retail's code only at N = 30 or 31, while StepPathFollower before it
// matches only up to N = 19 and ProcessPathFollowerContacts after it only up to 24, so no one unit at one N
// holds the three (docs/toolchain/loops.md, "The threshold by function"); EmitPathFollowerWheelParticles matches
// at 12 to 31 and the other three at any N.
// Choice: no boundary signal shows either edge; the cut was decided on 2026-11-12 on the threshold
// evidence. The edges are where the data cuts with the fewest crossings. This file's .data runs
// from 0x275500 (EmitPathFollowerWheelParticles's ranges) to 0x2755FC (UpdatePathFollowerSound's curves) and starts on 16
// because it holds the Vec4 at 0x275530 (retail's eight zero bytes before it show an object on
// 16 or a new file there; the type is ours). Starting it at 0x275518, past EmitPathFollowerWheelParticles's ranges,
// would need g_followerSoundSpeedScale to be a 12-byte object no reader shows; starting at 0x275530 would leave
// g_followerSpeedRamp and g_followerSoundSpeedScale in path_follower.cpp, read only here. As cut, g_nitroBoostTime (also read
// there) and g_nitroEffectFadeCurve are path_follower.cpp's, declared extern; world.cpp starts its .data
// at 0x275600. No .rodata, no .bss. Its name is ours, after its role: five of the path follower's
// helpers.
#include "common.h"
#include "assist_controller.h"
#include "game_clock.h"
#include "asm_func.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "switched_collider.h"
#include "state_trigger.h"
#include "globals.h"
#include "game_progress.h"
#include "value_range.h"
#include "object_finder.h"
#include "state_graph.h"
#include "effect_spawner.h"
#include "path_race.h"
#include "functions/flagged_object.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/pooled_object.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"

// A quadratic by its three coefficients (EmitPathFollowerWheelParticles, UpdatePathFollowerSound).
#include "quadratic_curve.h"

// The follower's wheels: the first two are the front ones, which steer [inference: left and right
// from the tilt's signs].
enum FollowerWheel {
    FOLLOWER_WHEEL_FRONT_LEFT = 0,
    FOLLOWER_WHEEL_FRONT_RIGHT = 1,
    FOLLOWER_WHEEL_REAR_LEFT = 2,
    FOLLOWER_WHEEL_REAR_RIGHT = 3,
    FOLLOWER_WHEEL_COUNT = 4
};

// A wheel throws its first emitter's particles only above this speed.
#define WHEEL_PARTICLE_MIN_SPEED 500.0f
// The sound bank whose levels use the narrower turn range [inference: one vehicle's set].
#define WHEEL_PARTICLE_NARROW_SOUND_BANK 3
// The flags of every wheel emission (the emitter's own meaning).
#define WHEEL_EMIT_FLAGS 0xC0
// PathEmitter's table slot (byte offset) that emits a WheelEmit.
#define PATH_EMITTER_EMIT_SLOT 0x7C

// The race progress: three markers a lap, each worth a tenth of the assist's rise; the first
// three places always raise it.
#define RACE_MARKERS_PER_LAP 3
#define RACE_PROGRESS_PER_MARKER 0.1f
#define RACE_ASSIST_PLACES 3

// PathMarker::kind as AdvancePathFollowerEntry reads it.
enum PathMarkerKind {
    PATH_MARKER_KIND_LAP = 0,       // a lap marker, passed in order
    PATH_MARKER_KIND_ZONE = 1       // a zone with its own emitters (the marker is its PathEmitters)
};

// The record a wheel's emitter (PathEmitter's slot at 0x7C) takes: flags, the spawn data and
// how many to spawn.
struct WheelEmit {
    s32 flags;              // 0x00: WHEEL_EMIT_FLAGS
    u8 pad04[0x3C - 0x04];
    void* spawn;            // 0x3C: the WheelSpawn
    s32 count;              // 0x40
    u8 pad44[0x50 - 0x44];
};

// Where and how a wheel's particles start: a point, a basis and a velocity.
struct WheelSpawn {
    Vec4 pos;              // 0x00
    Mat3 basis;            // 0x10
    Vec4 vel;              // 0x40
    u8 pad50[0x60 - 0x50];
};

typedef void (*EmitFn)(PathEmitter* self, WheelEmit* rec);

// path_follower.cpp's data.
extern float g_nitroBoostTime;
extern float g_nitroEffectFadeCurve[4];

extern "C" void* FillMemory(void* p, s32 value, s32 size);

f32 g_wheelParticleTurnRange[2] = { 0.400000006f, 0.800000012f };
f32 g_wheelParticleTurnRangeBank3[2] = { 0.0500000007f, 0.300000012f };
f32 g_wheelParticleTiltRange[2] = { 0.100000001f, 0.400000006f };
f32 g_followerSpeedRamp[3] = { 10.0f, 0.0f, 0.100000001f };
f32 g_followerSoundSpeedScale = 4000.0f;
Vec4 g_followerEngineAPitchCoefficients = { -0.5f, 0.699999988f, 0.0f, 0.0f };
f32 g_followerEngineAVolumeCoefficients[4] = { 1.0f, -0.5f, 0.0f, 0.0f };
f32 g_followerEngineAVolumeLimits[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
f32 g_followerEngineBPitchCoefficients[4] = { -0.5f, 2.0f, 0.0f, 0.0f };
f32 g_followerEngineBVolumeCoefficients[4] = { 0.5f, 4.0f, 0.0f, 0.0f };
f32 g_followerEngineBVolumeLimits[4] = { 0.0f, 2.0f, 0.0f, 0.0f };
f32 g_followerSoundMixCoefficients[4] = { 1.0f, -0.600000024f, 0.0f, 0.0f };
f32 g_followerSoundMixLimits[2] = { 0.25f, 1.0f };
f32 g_followerSoundBoost = 1.10000002f;
f32 g_followerSlideSpeedScale = 1000.0f;
f32 g_followerSlidePitchCoefficients[4] = { 0.5f, 0.25f, 0.0f, 0.0f };
f32 g_followerSlideVolumeCoefficients[4] = { 0.0f, 2.0f, -1.0f, 0.0f };
f32 g_followerSlideVolumeLimits[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
f32 g_followerSlideGainCoefficients[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
f32 g_followerSlideGainLimits[2] = { 0.0f, 1.0f };
f32 g_followerSlideSidewaysFactor = 0.75f;

// The wheels' particles, each frame the follower runs: the nitro effect's fade over the boost,
// then for each wheel the emitters of its two owed particle counts (the first thrown back with a
// random turn and tilt, the second plain at the contact).
void EmitPathFollowerWheelParticles(PathFollower* self)
{
    // The nitro's effect fades with the boost and stops at nothing.
    if (self->nitroEffect != 0) {
        f32 boostFraction = (g_gameTime - self->nitroTime) / g_nitroBoostTime;
        self->nitroEffect->rateScale = g_unitRange.Clamp(((QuadraticCurve*)g_nitroEffectFadeCurve)->Eval(boostFraction));
        EffectSpawner* effect = self->nitroEffect;
        if (effect->rateScale == 0.0f) {
            ((void (*)(BaseObject*))effect->desc->removeFromParent)(effect);
        }
    }
    f32 one = 1.0f;
    f32 zero = 0.0f;
    WheelSpawn spawn;
    for (u32 wheel = 0; wheel < FOLLOWER_WHEEL_COUNT; wheel++) {
        FollowerObjectSlot* slot = &self->wheels[wheel];
        // The first emitter, when it owes a particle and the follower is fast: thrown back from
        // the wheel's contact at the follower's speed, turned and tilted at random (the front
        // wheels also by the steering).
        if (one <= slot->firstEmitterOwed) {
            if (WHEEL_PARTICLE_MIN_SPEED < self->targetSpeed) {
                Vec4 radiusOffset;
                Vec4 direction;
                Mat3 rotation;
                Mat3 tiltRotation;
                f32* turnRange = (g_currentWorld->soundBank == WHEEL_PARTICLE_NARROW_SOUND_BANK) ? g_wheelParticleTurnRangeBank3 : g_wheelParticleTurnRange;
                // The angle is a statement of its own: &rotation is formed at the call, after it.
                f32 turn = RandomFloatInRange(turnRange[0], turnRange[1]);
                BuildAxisAngleMatrix(&g_unitYVector, turn, &rotation);
                // The tilt's range through a pointer, as the turn's: loop.c then moves its
                // address out of the loop with the %hi of its first word.
                f32* tiltRange = g_wheelParticleTiltRange;
                f32 tilt = RandomFloatInRange(tiltRange[0], tiltRange[1]);
                switch ((s32)wheel) {
                case FOLLOWER_WHEEL_FRONT_LEFT:
                    tilt = tilt + self->steerAngle;
                    break;
                case FOLLOWER_WHEEL_FRONT_RIGHT:
                    tilt = self->steerAngle - tilt;
                    break;
                case FOLLOWER_WHEEL_REAR_LEFT:
                    break;
                case FOLLOWER_WHEEL_REAR_RIGHT:
                    tilt = -tilt;
                    break;
                }
                s32 isFront = (s32)wheel < FOLLOWER_WHEEL_REAR_LEFT;
                BuildAxisAngleMatrix(&g_unitZVector, tilt, &tiltRotation);
                MulRotation(&rotation, tiltRotation, rotation);
                TransformPointBetweenFrames(0, self, &slot->contactPoint, &spawn.pos);
                // The start: the contact moved up to the wheel's centre and back down along the
                // turned axis, so the particle leaves the rim. The offset is stored in each arm:
                // the join after them makes CSE read it back from memory, as retail does;
                // cross-jumping merges the two tails.
                if (isFront) {
                    Vu0::Q(radiusOffset) = Vu0::FromFloats(zero, zero, self->frontWheelRadius);
                } else {
                    Vu0::Q(radiusOffset) = Vu0::FromFloats(zero, zero, self->rearWheelRadius);
                }
                Vu0::Q(spawn.pos) = Vu0::Sub(Vu0::Add(Vu0::Q(spawn.pos), Vu0::Q(radiusOffset)),
                                             Vu0::Rotate(rotation, Vu0::Q(radiusOffset)));
                TransformDirectionBetweenFrames(0, self, &slot->contactDirection, &direction);
                BuildBasisFromX(&direction, &spawn.basis);
                Vu0::Q(spawn.vel) = Vu0::FromFloats(-self->targetSpeed, zero, zero);
                Vu0::Q(spawn.vel) = Vu0::RotateUntied(rotation, Vu0::Q(spawn.vel));
                WheelEmit emission;
                emission.flags = WHEEL_EMIT_FLAGS;
                emission.count = (s32)slot->firstEmitterOwed;
                emission.spawn = &spawn;
                // The zone's emitter while in one, else the follower's own.
                PathEmitter* emitter = (self->activeZone != 0) ? self->activeZone->firstEmitter : self->firstEmitter;
                if (emitter != 0) {
                    if (emitter->takesLocalSpawn == 0) {
                        TransformStateToAncestorFrame(self, 0, &spawn.pos, &spawn.basis, &spawn.vel, 0);
                    }
                    ((EmitFn)emitter->vt[PATH_EMITTER_EMIT_SLOT / 4])(emitter, &emission);
                }
            }
            // Keep the fraction of a particle still owed.
            slot->firstEmitterOwed = slot->firstEmitterOwed - (f32)(s32)slot->firstEmitterOwed;
        }
        // The second emitter: plain particles at the contact.
        if (one <= slot->secondEmitterOwed) {
            Vec4 direction;
            WheelEmit emission;
            FillMemory(&spawn, 0, sizeof(spawn));
            TransformPointBetweenFrames(0, self, &slot->contactPoint, &spawn.pos);
            TransformDirectionBetweenFrames(0, self, &slot->contactDirection, &direction);
            BuildBasisFromX(&direction, &spawn.basis);
            emission.flags = WHEEL_EMIT_FLAGS;
            emission.count = (s32)slot->secondEmitterOwed;
            emission.spawn = &spawn;
            PathEmitter* emitter = (self->activeZone != 0) ? self->activeZone->secondEmitter : self->secondEmitter;
            if (emitter != 0) {
                ((EmitFn)emitter->vt[PATH_EMITTER_EMIT_SLOT / 4])(emitter, &emission);
            }
            slot->secondEmitterOwed = slot->secondEmitterOwed - (f32)emission.count;
        }
    }
}

// Spends a nitro when the driver fires one: its boost starts now (nitroTime) and its effect
// object is added back to the world (EmitPathFollowerWheelParticles fades and removes it).
void UseNitro(PathFollower* self)
{
    self->nitroTime = g_gameTime;
    self->nitros = self->nitros - 1;
    BaseObject* effect = self->nitroEffect;
    if (effect != 0) {
        effect->desc->addToParent(effect);
    }
}

// Records how far the player's follower got in a lost race (AdvancePathFollowerEntry when a rival
// finished first, ActivatePauseMenuSelection on a retry): from its laps and marker (three markers
// a lap, a tenth each, kept 0..1) it raises the assist level when it is in the first three places
// (or its place was reached before), and marks its place and every place behind it reached in the
// level's record.
void RecordPathFollowerProgress(PathFollower* self)
{
    f32 lo = 0.0f;
    f32 hi = 1.0f;
    s32 lapsDone = self->lap - 1;
    f32 progress = (f32)(lapsDone * RACE_MARKERS_PER_LAP + self->currentMarker->index) * RACE_PROGRESS_PER_MARKER;
    if (progress < lo) {
        progress = lo;
    } else if (hi < progress) {
        progress = hi;
    }
    // In the first three places, or a place reached before, the assist rises; then this place and
    // every place behind it are marked reached in the level's record (a bit per place).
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
        LevelRecord* level = g_currentLevel;
        u8* marks = level->progressMarks;
        u8* byte = marks + placeMark / 8;
        s32 bit = 1 << (placeMark & 7);
        if ((*byte & bit) == 0) {
            *byte = (u8)(*byte | bit);
            level->progressMarkCount++;
        }
    }
}

// For each entry marker the follower moves into or out of, each frame it drives: a lap marker
// entered in order advances the current marker, counts the laps and past the last one moves the
// race's state walker on; a zone marker is the follower's active zone (activeZone) while inside
// it. Its loop's constants leave the loop as retail's only at this file's threshold of 94
// (docs/toolchain/loops.md, "A threshold of 94").
void AdvancePathFollowerEntry(PathFollower* self, s32 markerPassed /* unread */)
{
    for (s32 i = 0; i < self->markerCount; i++) {
        PathMarker* marker = &self->markers[i];
        s32 inside = TestPointAgainstObjectShape((ObjectGatherer*)marker->item, &self->pos);
        if (inside == marker->inside) {
            continue;
        }
        s32 kind = marker->kind;
        marker->inside = inside;
        switch (kind) {
        // A lap marker entered in order: the first marker ends a lap; past the last lap the race
        // walker moves on (won for the player first, rival finished for another racer first,
        // lost for the player after).
        case PATH_MARKER_KIND_LAP:
            if (inside != 0 && marker->next == self->currentMarker) {
                self->currentMarker = marker;
                if (marker == self->firstMarker) {
                    s32 lap = self->lap + 1;
                    self->lap = lap;
                    if (self->lapCount < lap) {
                        void* walker = ((StateGraph*)FindFirstObjectById(self->world, OBJECT_SEARCH_NEAREST, RACE_GRAPH_ID, self))->walkers.head;
                        s32 key;
                        GetStateWalkerTargetKey((StateWalker*)walker, &key);
                        if (key == -1) {
                            GetStateWalkerCurrentKey((StateWalker*)walker, &key);
                        }
                        if (self == GetActiveSwitchedCollider()) {
                            self->lap = self->lapCount;
                        }
                        switch (key) {
                        case RACE_KEY_RACING:
                            if (self == GetActiveSwitchedCollider()) {
                                SetStateWalkerTarget((StateWalker*)walker, RACE_KEY_WON);
                                ResetAssist(&g_assistController);
                            } else {
                                SetStateWalkerTarget((StateWalker*)walker, RACE_KEY_RIVAL_FINISHED);
                            }
                            break;
                        case RACE_KEY_RIVAL_FINISHED:
                            if (self == GetActiveSwitchedCollider()) {
                                SetStateWalkerTarget((StateWalker*)walker, RACE_KEY_LOST);
                                RecordPathFollowerProgress(self);
                            }
                            break;
                        }
                    }
                }
            }
            break;
        // A zone marker: its emitters while inside.
        case PATH_MARKER_KIND_ZONE:
            if (inside != 0) {
                self->activeZone = (PathEmitters*)marker;
            } else {
                self->activeZone = 0;
            }
            break;
        }
    }
}

// Per-frame update of the follower's engine sound (when its sound is playing): eases a speed value
// toward the target speed (as a 0..1 fraction of g_followerSoundSpeedScale) and derives the two
// engine sounds' pitch and volume from it and from how much of the velocity is along the
// follower's forward axis, then the tyres' slide sound from its sideways drift. Each curve is a
// quadratic of the mix, clamped to its limits. (The three 0..1 clamps are written out: an inline
// clamp helper changes the code.)
void UpdatePathFollowerSound(PathFollower* self, f32 dt)
{
    typedef Vu0::Vec Vec;
    if (*(PlayingSound**)self->engineSoundA == 0) {
        return;
    }
    // The engines: their pitch and volume from a mix of the forward speed and the eased speed.
    f32 targetFraction = self->targetSpeed / g_followerSoundSpeedScale;
    f32 lo = 0.0f;
    f32 hi = 1.0f;
    if (targetFraction < lo) {
        targetFraction = lo;
    } else if (hi < targetFraction) {
        targetFraction = hi;
    }
    self->soundSpeed = ApproachValueWithRamp(self->soundSpeed, targetFraction, dt, (RampProfile*)g_followerSpeedRamp, 0);
    f32 forwardFraction = Vu0::ToFloat(Vu0::Dot(Vec::Of(self->velocity), Vec::Of(self->worldRot.r[0]))) / g_followerSoundSpeedScale;
    f32 lo1 = 0.0f;
    f32 hi1 = 1.0f;
    f32 share;
    if (forwardFraction < lo1) {
        share = lo1;
    } else if (hi1 < forwardFraction) {
        share = hi1;
    } else {
        share = forwardFraction;
    }
    f32 mix = ((ValueRange*)g_followerSoundMixLimits)->Limit(((QuadraticCurve*)g_followerSoundMixCoefficients)->Eval(self->drive));
    mix = (1.0f - mix) * share + mix * g_followerSoundBoost * self->soundSpeed;
    SetSoundRecordPitch(*(PlayingSound**)self->engineSoundA, ((QuadraticCurve*)&g_followerEngineAPitchCoefficients)->Eval(mix) + self->engineAPitchOffset);
    SetSoundRecordVolume(*(PlayingSound**)self->engineSoundA,
                         ((ValueRange*)g_followerEngineAVolumeLimits)->Clamp(((QuadraticCurve*)g_followerEngineAVolumeCoefficients)->Eval(mix)));
    SetSoundRecordPitch(*(PlayingSound**)self->engineSoundB, ((QuadraticCurve*)g_followerEngineBPitchCoefficients)->Eval(mix) + self->engineBPitchOffset);
    SetSoundRecordVolume(*(PlayingSound**)self->engineSoundB,
                         ((ValueRange*)g_followerEngineBVolumeLimits)->Clamp(((QuadraticCurve*)g_followerEngineBVolumeCoefficients)->Eval(mix)));
    // The slide: by the sideways drift (and the overspeed), scaled by the drive.
    Vec4 localVelocity;
    Vec4 drift;
    TransformDirectionBetweenFrames(0, self, &self->velocity, &localVelocity);
    Vu0::Q(drift) = Vu0::MulAddX(Vec::Of(localVelocity), Vec::Of(g_unitXVector), Vec::Scalar(-self->targetSpeed)).q;
    drift.x = drift.x * g_followerSlideSidewaysFactor;
    f32 driftFraction = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(drift), Vu0::Q(drift)))) / g_followerSlideSpeedScale;
    f32 lo2 = 0.0f;
    f32 hi2 = 1.0f;
    f32 slide;
    if (driftFraction < lo2) {
        slide = lo2;
    } else if (hi2 < driftFraction) {
        slide = hi2;
    } else {
        slide = driftFraction;
    }
    slide = slide * ((ValueRange*)g_followerSlideGainLimits)->Clamp(((QuadraticCurve*)g_followerSlideGainCoefficients)->Eval(self->drive));
    SetSoundRecordPitch(*(PlayingSound**)self->slideSound, ((QuadraticCurve*)g_followerSlidePitchCoefficients)->Eval(slide) + self->slidePitchOffset);
    SetSoundRecordVolume(*(PlayingSound**)self->slideSound,
                         ((ValueRange*)g_followerSlideVolumeLimits)->Clamp(((QuadraticCurve*)g_followerSlideVolumeCoefficients)->Eval(slide)));
}
