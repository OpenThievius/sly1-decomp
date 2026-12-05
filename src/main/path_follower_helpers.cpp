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

// The record a wheel's emitter (PathEmitter's slot at 0x7C) takes: flags, the spawn data and
// how many to spawn.
struct WheelEmit {
    s32 flags;              // 0x00: 0xC0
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

// The wheels' particles: the nitro effect's fade over the boost, then for each wheel the emitters of its two
// spawn counts (the first with a random turn and tilt, the second plain).
void EmitPathFollowerWheelParticles(PathFollower* self)
{
    // The nitro's effect fades with the boost and stops at nothing.
    if (self->nitroEffect != 0) {
        f32 t = (g_gameTime - self->nitroTime) / g_nitroBoostTime;
        self->nitroEffect->rateScale = g_unitRange.Clamp(((QuadraticCurve*)g_nitroEffectFadeCurve)->Eval(t));
        EffectSpawner* o = self->nitroEffect;
        if (o->rateScale == 0.0f) {
            ((void (*)(BaseObject*))o->desc->removeFromParent)(o);
        }
    }
    f32 one = 1.0f;
    f32 zero = 0.0f;
    WheelSpawn spawn;
    for (u32 i = 0; i < 4; i++) {
        FollowerObjectSlot* s = &self->wheels[i];
        // The first emitter, when it owes a particle and the follower is fast: thrown back from
        // the wheel's contact at the follower's speed, turned and tilted at random (the front
        // wheels also by the steering).
        if (one <= s->firstEmitterOwed) {
            if (500.0f < self->targetSpeed) {
                Vec4 off;
                Vec4 dir;
                Mat3 m;
                Mat3 n;
                f32* range = (g_currentWorld->soundBank == 3) ? g_wheelParticleTurnRangeBank3 : g_wheelParticleTurnRange;
                // The angle is a statement of its own: &m is formed at the call, after it.
                f32 a = RandomFloatInRange(range[0], range[1]);
                BuildAxisAngleMatrix(&g_unitYVector, a, &m);
                // The tilt's range through a pointer, as the turn's: loop.c then moves its
                // address out of the loop with the %hi of its first word.
                f32* tilt = g_wheelParticleTiltRange;
                f32 b = RandomFloatInRange(tilt[0], tilt[1]);
                switch ((s32)i) {
                case 0:
                    b = b + self->steerAngle;
                    break;
                case 1:
                    b = self->steerAngle - b;
                    break;
                case 2:
                    break;
                case 3:
                    b = -b;
                    break;
                }
                s32 front = (s32)i < 2;
                BuildAxisAngleMatrix(&g_unitZVector, b, &n);
                MulRotation(&m, n, m);
                TransformPointBetweenFrames(0, self, &s->contactPoint, &spawn.pos);
                // The offset stored in each arm: the join after them makes CSE read it back
                // from memory, as retail does; cross-jumping merges the two tails.
                if (front) {
                    Vu0::Q(off) = Vu0::FromFloats(zero, zero, self->frontWheelRadius);
                } else {
                    Vu0::Q(off) = Vu0::FromFloats(zero, zero, self->rearWheelRadius);
                }
                Vu0::Q(spawn.pos) = Vu0::Sub(Vu0::Add(Vu0::Q(spawn.pos), Vu0::Q(off)),
                                             Vu0::Rotate(m, Vu0::Q(off)));
                TransformDirectionBetweenFrames(0, self, &s->contactDirection, &dir);
                BuildBasisFromX(&dir, &spawn.basis);
                Vu0::Q(spawn.vel) = Vu0::FromFloats(-self->targetSpeed, zero, zero);
                Vu0::Q(spawn.vel) = Vu0::RotateUntied(m, Vu0::Q(spawn.vel));
                WheelEmit rec;
                rec.flags = 0xC0;
                rec.count = (s32)s->firstEmitterOwed;
                rec.spawn = &spawn;
                PathEmitter* e = (self->activeZone != 0) ? self->activeZone->firstEmitter : self->firstEmitter;
                if (e != 0) {
                    if (e->takesLocalSpawn == 0) {
                        TransformStateToAncestorFrame(self, 0, &spawn.pos, &spawn.basis, &spawn.vel, 0);
                    }
                    ((EmitFn)e->vt[0x7C / 4])(e, &rec);
                }
            }
            s->firstEmitterOwed = s->firstEmitterOwed - (f32)(s32)s->firstEmitterOwed;
        }
        // The second emitter: plain particles at the contact.
        if (one <= s->secondEmitterOwed) {
            Vec4 dir;
            WheelEmit rec;
            FillMemory(&spawn, 0, 0x60);
            TransformPointBetweenFrames(0, self, &s->contactPoint, &spawn.pos);
            TransformDirectionBetweenFrames(0, self, &s->contactDirection, &dir);
            BuildBasisFromX(&dir, &spawn.basis);
            rec.flags = 0xC0;
            rec.count = (s32)s->secondEmitterOwed;
            rec.spawn = &spawn;
            PathEmitter* e = (self->activeZone != 0) ? self->activeZone->secondEmitter : self->secondEmitter;
            if (e != 0) {
                ((EmitFn)e->vt[0x7C / 4])(e, &rec);
            }
            s->secondEmitterOwed = s->secondEmitterOwed - (f32)rec.count;
        }
    }
}

// Spends a nitro: its boost starts now (nitroTime) and its effect object is started (slot 2).
void UseNitro(PathFollower* self)
{
    self->nitroTime = g_gameTime;
    self->nitros = self->nitros - 1;
    BaseObject* effect = self->nitroEffect;
    if (effect != 0) {
        effect->desc->addToParent(effect);
    }
}

// Records the follower's race progress: from its lap and marker (3 markers per lap, a tenth each,
// kept 0..1) it raises the assist level and extra-life meter when it is in the first places (or the place's bit is set
// in the entry), and then goes on with the places behind it.
void RecordPathFollowerProgress(PathFollower* self)
{
    f32 lo = 0.0f;
    f32 hi = 1.0f;
    s32 idx = self->lap - 1;
    f32 f = (f32)(idx * 3 + self->currentMarker->index) * 0.1f;
    if (f < lo) {
        f = lo;
    } else if (hi < f) {
        f = hi;
    }
    // In the first three places, or a place reached before, the assist rises; then this place and
    // every place behind it are marked reached in the level's record.
    s32 mark = self->placeCount - self->place;
    s32 t = 0;
    if (mark >= 3) {
        s32 mk = 1 << (mark & 7);
        t = g_currentLevel->progressMarks[mark / 8] & mk;
    }
    if (mark < 3 || t) {
        RaiseAssistForFailure(&g_assistController, f);
    }
    if (mark >= 0) {
        do {
            LevelRecord* g = g_currentLevel;
            u8* bb = g->progressMarks;
            u8* byte = bb + mark / 8;
            s32 mask = 1 << (mark & 7);
            if ((*byte & mask) == 0) {
                *byte = (u8)(*byte | mask);
                g->progressMarkCount++;
            }
            mark--;
        } while (mark >= 0);
    }
}

// For each entry marker the follower moves into or out of: kind 0 advances the current entry,
// counts the laps and at the last one moves the state walker on; kind 1 holds the marker at +0xAFC
// while inside it. Its loop's constants leave the loop as retail's only at this file's threshold
// of 94 (docs/toolchain/loops.md, "A threshold of 94").
void AdvancePathFollowerEntry(PathFollower* self, s32 v)
{
    for (s32 i = 0; i < self->markerCount; i++) {
        PathMarker* e = &self->markers[i];
        s32 r = TestPointAgainstObjectShape((ObjectGatherer*)e->item, &self->pos);
        if (r == e->inside) {
            continue;
        }
        s32 kind = e->kind;
        e->inside = r;
        switch (kind) {
        // A lap marker entered in order: the first marker ends a lap; past the last lap the race
        // walker moves on (0x432 for the player first, 0x430 for another racer first, 0x431 for
        // the player after).
        case 0:
            if (r != 0 && e->next == self->currentMarker) {
                self->currentMarker = e;
                if (e == self->firstMarker) {
                    s32 n = self->lap + 1;
                    self->lap = n;
                    if (self->lapCount < n) {
                        void* w = ((StateGraph*)FindFirstObjectById(self->world, 4, 0x42C, self))->walkers.head;
                        s32 key;
                        GetStateWalkerTargetKey((StateWalker*)w, &key);
                        if (key == -1) {
                            GetStateWalkerCurrentKey((StateWalker*)w, &key);
                        }
                        if (self == GetActiveSwitchedCollider()) {
                            self->lap = self->lapCount;
                        }
                        switch (key) {
                        case 0x42F:
                            if (self == GetActiveSwitchedCollider()) {
                                SetStateWalkerTarget((StateWalker*)w, 0x432);
                                ResetAssist(&g_assistController);
                            } else {
                                SetStateWalkerTarget((StateWalker*)w, 0x430);
                            }
                            break;
                        case 0x430:
                            if (self == GetActiveSwitchedCollider()) {
                                SetStateWalkerTarget((StateWalker*)w, 0x431);
                                RecordPathFollowerProgress(self);
                            }
                            break;
                        }
                    }
                }
            }
            break;
        // A zone marker: its emitters while inside.
        case 1:
            if (r != 0) {
                self->activeZone = (PathEmitters*)e;
            } else {
                self->activeZone = 0;
            }
            break;
        }
    }
}

// Per-frame update of the follower's engine sound (when its sound is playing): eases a speed value
// toward the target speed (as a 0..1 fraction of g_followerSoundSpeedScale) and derives the sound's
// pitch and volume from it and from how much of the velocity is along the follower's forward axis.
void UpdatePathFollowerSound(PathFollower* self, f32 dt)
{
    typedef Vu0::Vec Vec;
    if (*(PlayingSound**)self->engineSoundA == 0) {
        return;
    }
    // The engines: their pitch and volume from a mix of the forward speed and the eased speed.
    f32 t = self->targetSpeed / g_followerSoundSpeedScale;
    f32 lo = 0.0f;
    f32 hi = 1.0f;
    if (t < lo) {
        t = lo;
    } else if (hi < t) {
        t = hi;
    }
    self->soundSpeed = ApproachValueWithRamp(self->soundSpeed, t, dt, (RampProfile*)g_followerSpeedRamp, 0);
    f32 fwd = Vu0::ToFloat(Vu0::Dot(Vec::Of(self->velocity), Vec::Of(self->worldRot.r[0]))) / g_followerSoundSpeedScale;
    f32 lo1 = 0.0f;
    f32 hi1 = 1.0f;
    f32 share;
    if (fwd < lo1) {
        share = lo1;
    } else if (hi1 < fwd) {
        share = hi1;
    } else {
        share = fwd;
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
    Vec4 local;
    Vec4 drift;
    TransformDirectionBetweenFrames(0, self, &self->velocity, &local);
    Vu0::Q(drift) = Vu0::MulAddX(Vec::Of(local), Vec::Of(g_unitXVector), Vec::Scalar(-self->targetSpeed)).q;
    drift.x = drift.x * g_followerSlideSidewaysFactor;
    f32 d = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(drift), Vu0::Q(drift)))) / g_followerSlideSpeedScale;
    f32 lo2 = 0.0f;
    f32 hi2 = 1.0f;
    f32 slide;
    if (d < lo2) {
        slide = lo2;
    } else if (hi2 < d) {
        slide = hi2;
    } else {
        slide = d;
    }
    slide = slide * ((ValueRange*)g_followerSlideGainLimits)->Clamp(((QuadraticCurve*)g_followerSlideGainCoefficients)->Eval(self->drive));
    SetSoundRecordPitch(*(PlayingSound**)self->slideSound, ((QuadraticCurve*)g_followerSlidePitchCoefficients)->Eval(slide) + self->slidePitchOffset);
    SetSoundRecordVolume(*(PlayingSound**)self->slideSound,
                         ((ValueRange*)g_followerSlideVolumeLimits)->Clamp(((QuadraticCurve*)g_followerSlideVolumeCoefficients)->Eval(slide)));
}
