// SPDX-License-Identifier: CC0-1.0
// The vehicle: its set-up, its physics on four sprung wheels, and the driving of one that follows a path by
// itself, which keeps a pace, picks a line past the others and steers. The rest is in vehicle_update.cpp
// and vehicle_effects.cpp.
#include "common.h"
#include "class_id.h"
#include "game_clock.h"
#include "vu0.h"
#include "agent.h"
#include "vehicle.h"
#include "shapes.h"
#include "screen_element.h"
#include "object_link.h"
#include "world.h"
#include "value_range.h"
#include "path_curve_object.h"
#include "fpu.h"
#include "object_finder.h"
#include "level_data_ids.h"
#include "sound_effect_id.h"
#include "functions/collider.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/path_curve.h"
#include "functions/placed_object.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/world.h"
#include "functions/vehicle_update.h"
#include "point_object.h"
#include "functions/sound_system.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/object_finder.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/screen_element.h"
#include "math_constants.h"
#include "scalar_math.h"
#include "scaled_quadword.h"
#include "libm.h"
#include "state_walker.h"
#include "unaligned_word.h"

// How far the sounds of the engine and the tires are heard, and up to where at full volume.
#define VEHICLE_SOUND_FAR_RANGE 6000.0f
#define VEHICLE_SOUND_NEAR_RANGE 1000.0f

f32 g_pathLookAhead = 850.0f;
s32 g_vehicleTallyGoal = 60;
f32 g_nitroBoostTime = 1.25f;
f32 g_nitroCooldown = 0.75f;
PaddedQuadratic g_nitroSpeedCurve = { { 1.35f, 0.0f, -0.35f } };
ValueRange g_nitroSpeedRange = { 1.0f, 1.35f };
PaddedQuadratic g_nitroGripCurve = { { 1.5f, 0.0f, -0.5f } };
ValueRange g_nitroGripRange = { 1.0f, 1.5f };
PaddedQuadratic g_nitroAccelCurve = { { 9000.0f, 0.0f, -9000.0f } };
ValueRange g_nitroAccelRange = { 0.0f, 9000.0f };
PaddedQuadratic g_nitroEffectFadeCurve = { { 1.0f, -1.0f, 0.0f } };
// The base paces of a vehicle until the level sets them: top speed all the way.
VehicleBasePaces g_vehicleDefaultPaces = {
    { { { 1.0f, 0.0f, 0.0f } }, { 1.0f, 1.0f } },
    { { { 1.0f, 0.0f, 0.0f } }, { 1.0f, 1.0f } }
};
PaddedQuadratic g_vehicleDefaultAssistCurve = { { 0.0f, 1.0f, 0.0f } };
ObjectLink g_vehicleLinks[] = {
    { OBJECT_LINK_NO_START, VEHICLE_FRONT_RIGHT_WHEEL_ID, offsetof(Vehicle, wheels[VEHICLE_WHEEL_FRONT_RIGHT].part) },
    { OBJECT_LINK_NO_START, VEHICLE_FRONT_LEFT_WHEEL_ID, offsetof(Vehicle, wheels[VEHICLE_WHEEL_FRONT_LEFT].part) },
    { OBJECT_LINK_NO_START, VEHICLE_REAR_RIGHT_WHEEL_ID, offsetof(Vehicle, wheels[VEHICLE_WHEEL_REAR_RIGHT].part) },
    { OBJECT_LINK_NO_START, VEHICLE_REAR_LEFT_WHEEL_ID, offsetof(Vehicle, wheels[VEHICLE_WHEEL_REAR_LEFT].part) },
    { 0, VEHICLE_FRONT_RIGHT_STRUT_TOP_ID, offsetof(Vehicle, wheels[VEHICLE_WHEEL_FRONT_RIGHT].strutTop) },
    { 0, VEHICLE_FRONT_LEFT_STRUT_TOP_ID, offsetof(Vehicle, wheels[VEHICLE_WHEEL_FRONT_LEFT].strutTop) },
    { 0, VEHICLE_REAR_RIGHT_STRUT_TOP_ID, offsetof(Vehicle, wheels[VEHICLE_WHEEL_REAR_RIGHT].strutTop) },
    { 0, VEHICLE_REAR_LEFT_STRUT_TOP_ID, offsetof(Vehicle, wheels[VEHICLE_WHEEL_REAR_LEFT].strutTop) },
    { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, VEHICLE_FRONT_RIGHT_SUSPENSION_ID,
      offsetof(Vehicle, wheels[VEHICLE_WHEEL_FRONT_RIGHT].suspensionBone) },
    { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, VEHICLE_FRONT_LEFT_SUSPENSION_ID,
      offsetof(Vehicle, wheels[VEHICLE_WHEEL_FRONT_LEFT].suspensionBone) },
    { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, VEHICLE_REAR_RIGHT_SUSPENSION_ID,
      offsetof(Vehicle, wheels[VEHICLE_WHEEL_REAR_RIGHT].suspensionBone) },
    { OBJECT_LINK_NO_START | OBJECT_LINK_OPTIONAL, VEHICLE_REAR_LEFT_SUSPENSION_ID,
      offsetof(Vehicle, wheels[VEHICLE_WHEEL_REAR_LEFT].suspensionBone) },
    { 0, VEHICLE_SHADOW_ID, offsetof(Vehicle, shadow) },
    { OBJECT_LINK_OPTIONAL, VEHICLE_FRONT_AXLE_ID, offsetof(Vehicle, frontAxle) },
    { OBJECT_LINK_OPTIONAL, VEHICLE_REAR_AXLE_ID, offsetof(Vehicle, rearAxle) },
    { OBJECT_LINK_OPTIONAL, VEHICLE_GRAPH_ID, offsetof(Vehicle, walkerGraph) },
    { OBJECT_LINK_OPTIONAL, VEHICLE_BUMPER_ID, offsetof(Vehicle, bumper) },
    { OBJECT_LINK_SEARCH_UNATTACHED | OBJECT_LINK_OPTIONAL, VEHICLE_NITRO_EFFECT_ID, offsetof(Vehicle, nitroEffect) },
    { OBJECT_LINK_SEARCH_UNATTACHED, VEHICLE_SPIN_EMITTER_ID, offsetof(Vehicle, spinEmitter) },
    { OBJECT_LINK_SEARCH_UNATTACHED, VEHICLE_TRAIL_EMITTER_ID, offsetof(Vehicle, trailEmitter) }
};
f32 g_uprightSteerDelay = 1.0f;
f32 g_pushRecoveryTime = 2.0f;
PaddedQuadratic g_uprightGains = { { 0.0f, 30.0f, 3.0f } };
PaddedQuadratic g_wheelTrailCurve = { { 0.0f, 0.01f, 0.0f } };
ValueRange g_wheelTrailRange = { 0.0f, 45.0f };
f32 g_suspensionDampingGain = 15.0f;
f32 g_suspensionSpringGain = 90.0f;
PaddedQuadratic g_suspensionDampingCurve = { { 0.0f, 0.25f, 0.75f } };
PaddedQuadratic g_suspensionSpringCurve = { { 0.0f, 0.0f, 1.0f } };
PaddedQuadratic g_airSpinDampingCurve = { { 0.0f, 0.0f, 1.0f } };
PaddedQuadratic g_airSpinDampingGains = { { 0.0f, 2.5f, 0.25f } };
f32 g_fullWheelLoad = 6000.0f;
f32 g_gripLimitCap = 11250.0f;
f32 g_steerRateGain = 7.0f;
f32 g_steerSpeedCap = 2500.0f;
PaddedQuadratic g_steerSpeedCurve = { { 1.0f, -1.0f, 0.0f } };
PaddedQuadratic g_headingAlignCurve = { { 0.5f, 1.0f, 0.0f } };
ValueRange g_headingAlignRange = { 0.5f, 1.0f };
RampProfile g_speedRampBelow = { 4000.0f, 0.0f, 2.0f, 0.0f };
RampProfile g_speedRampAbove = { 2000.0f, 0.0f, 1.0f, 0.0f };
PaddedQuadratic g_wheelSpinCurve = { { 0.0f, 0.03333333f, 0.0f } };
ValueRange g_wheelSpinRange = { 0.0f, 50.0f };
f32 g_forceLeverDrop = -10.0f;
RampProfile g_paceRamp = { 0.05f, 0.0f, 0.25f, 0.0f };
ValueRange g_paceChangeInterval = { 1.5f, 2.5f };
PaddedQuadratic g_avoidSpanCurve = { { 1000.0f, -0.5f, 0.0f } };
ValueRange g_avoidSpanRange = { 0.0f, 625.0f };
ValueRange g_sideOffsetRange = { -1300.0f, 1300.0f };
RampProfileHead g_sideOffsetRamp = { 1125.0f, 0.0f, 0.1f };
f32 g_turnProbeLength = 750.0f;
f32 g_cornerSpeedFactor[] = { 1.0f, 0.0f }; // the second is unused
RampProfileHead g_steerAngleRamp = { 8.0f, 0.0f, 0.25f };
f32 g_steerAngleLimit = 0.7f;
f32 g_steerAngleGain = 0.5f;

void InitVehicle(Vehicle* self)
{
    InitControllable(self);
    self->rearWheelRadius = 50.0f;
    self->frontWheelRadius = 50.0f;
    self->maxSpeed = 3000.0f;
    self->sideLimit = 1300.0f;
    self->grip = 2.0f;
    self->lapCount = 3;
    self->assistCurve = g_vehicleDefaultAssistCurve;
    CopyMemory(&self->basePaces, &g_vehicleDefaultPaces, sizeof(self->basePaces));
    ResetVehicle(self);
}

// Starts a sound that moves with the vehicle.
static inline void StartVehicleSound(Vehicle* self, s32 id, PlayingSound** sound)
{
    const f32& farRange = VEHICLE_SOUND_FAR_RANGE;
    const f32& nearRange = VEHICLE_SOUND_NEAR_RANGE;
    const f32& volume = 1.0f;
    const f32& pitch = 0.0f;
    const f32& dopplerScale = 0.5f;
    StartSoundEffect(id, sound, self, NULL, farRange, nearRange, volume, pitch, dopplerScale, NULL, NULL);
}

// Starts the sounds of the engine and of sliding, in the levels whose sound bank has them.
static inline void StartVehicleSounds(Vehicle* self)
{
    s32 revSound;
    s32 idleSound;
    s32 slideSound;
    // The engine of a rival sounds different from the player's
    switch (g_currentWorld->soundBank) {
    case 3:
        revSound = self->enabled ? SOUND_EFFECT_BANK3_VEHICLE_ENGINE_REV_PLAYER : SOUND_EFFECT_BANK3_VEHICLE_ENGINE_REV_RIVAL;
        idleSound = SOUND_EFFECT_BANK3_VEHICLE_ENGINE_IDLE;
        slideSound = SOUND_EFFECT_BANK3_VEHICLE_SLIDE;
        break;
    case 5:
        revSound = self->enabled ? SOUND_EFFECT_BANK5_VEHICLE_ENGINE_REV_PLAYER : SOUND_EFFECT_BANK5_VEHICLE_ENGINE_REV_RIVAL;
        idleSound = SOUND_EFFECT_BANK5_VEHICLE_ENGINE_IDLE;
        slideSound = SOUND_EFFECT_BANK5_VEHICLE_SLIDE;
        break;
    case 6:
        revSound = self->enabled ? SOUND_EFFECT_BANK6_VEHICLE_ENGINE_REV_PLAYER : SOUND_EFFECT_BANK6_VEHICLE_ENGINE_REV_RIVAL;
        idleSound = SOUND_EFFECT_BANK6_VEHICLE_ENGINE_IDLE;
        slideSound = SOUND_EFFECT_BANK6_VEHICLE_SLIDE;
        break;
    default:
        return;
    }
    StartVehicleSound(self, revSound, &self->engineRevSound);
    StartVehicleSound(self, idleSound, &self->engineIdleSound);
    StartVehicleSound(self, slideSound, &self->slideSound);
    self->slidePitchOffset = self->engineRevPitchOffset = self->engineIdlePitchOffset = self->unusedPitchOffset =
        RandomFloatInRange(-0.1f, 0.1f);
}

// Has a caption show its own count, from 0.
static inline void CountFromZero(CounterCaption* caption)
{
    STORE_WORD(&caption->ownCount, 0);
    caption->target = &caption->ownCount;
}

// Finds its parts and its driver, starts its engine and tires sounding and, for the tally contest, listens
// for what is hit and starts both counts from 0.
void StartVehicle(Vehicle* self)
{
    BaseObject* tallyColliders[16];
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_vehicleLinks), g_vehicleLinks);
    self->targetHeading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    if (self->walkerGraph) {
        self->walker = CreateStateWalker(self->walkerGraph, self, STATE_WALKER_KEY_NONE, 0);
        SetStateWalkerTarget(self->walker, self->kind == VEHICLE_KIND_TALLY ? WALKER_KEY_IDLE : WALKER_KEY_REST);
    }
    StartVehicleSounds(self);
    Agent* partner = (Agent*)FindFirstObjectById(g_currentWorld, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                 OBJECT_ID_PARTNER, self);
    if (partner) {
        self->partner = partner;
        self->collector.pickupReachObject = partner;
        self->collector.pickupReachRadius = 200.0f;
    }
    if (self->kind == VEHICLE_KIND_TALLY) {
        s32 count = GatherObjectsWithId(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_WORLD,
                                        VEHICLE_TALLY_COLLIDER_ID, NULL, ARRAY_COUNT(tallyColliders), tallyColliders);
        for (s32 i = 0; i < count; i++) {
            tallyColliders[i]->desc->addListener(tallyColliders[i], self);
        }
        CountFromZero(&g_vanTallyCaption);
        CountFromZero(&g_fireSlugTallyCaption);
    }
    for (s32 i = 0; i < VEHICLE_WHEEL_COUNT; i++) {
        VehicleWheel* wheel = &self->wheels[i];
        wheel->placedPos = wheel->part->pos;
    }
    ResetVehicle(self);
}

// Stores v made unit length in out. Returns its length.
static inline f32 NormalizeInto(Vec4& out, Vec4 v)
{
    u128 len = Vu0::Length(Vu0::Q(v));
    Vu0::Q(out) = Vu0::DivX(Vu0::Q(v), len);
    return Vu0::ToFloat(len);
}

// Turns a body that has not stood upright for a while upright, but not soon after a push.
static inline void TurnVehicleUpright(Vehicle* self, f32 dt)
{
    if (g_gameClock.time - self->uprightTime > g_uprightSteerDelay && g_gameClock.time - self->pushedTime > g_pushRecoveryTime) {
        Mat3 upright;
        RotateMatrixUpright(&self->rot, NULL, &upright);
        SteerColliderTowardRotation(self, &upright, g_uprightGains.c, NULL, NULL, dt);
    }
}

// Lets the spin of a vehicle in the air die out, the faster the longer ago it was pushed.
static inline void DampVehicleSpin(Vehicle* self, f32 dt)
{
    f32 pushRecovery = (g_gameClock.time - self->pushedTime) / g_pushRecoveryTime;
    f32 damping = g_unitRange.Clamp(g_airSpinDampingCurve.Eval(pushRecovery));
    PaddedQuadratic spinGains;
    StoreScaledQuadword(&spinGains, damping, &g_airSpinDampingGains);
    SteerColliderTowardRotation(self, NULL, NULL, &g_zeroVector, spinGains.c, dt);
}

// The push of a strut's damper and of its spring, per unit of the vehicle's mass, each stronger the further the strut
// is pressed in (0 to 1).
static inline f32 GetSuspensionDamping(f32 closingSpeed, f32 compression)
{
    return closingSpeed
        * (g_suspensionDampingCurve.c[0]
           + compression * (g_suspensionDampingCurve.c[1] + compression * g_suspensionDampingCurve.c[2]))
        * g_suspensionDampingGain;
}

static inline f32 GetSuspensionSpring(f32 depth, f32 compression)
{
    return depth
        * (g_suspensionSpringCurve.c[0]
           + compression * (g_suspensionSpringCurve.c[1] + compression * g_suspensionSpringCurve.c[2]))
        * g_suspensionSpringGain;
}

// Ramps a racing vehicle's acceleration toward the target speed. A nitro may add more than the ramp.
static inline void LimitRaceAcceleration(Vehicle* self, f32 speed, f32 nitroAccel, f32 dt, f32* accel)
{
    f32 rampAccel;
    if (speed < self->targetSpeed) {
        ApproachValueWithRamp(speed, self->targetSpeed, dt, &g_speedRampBelow.ramp, &rampAccel);
        *accel = MinF(MaxF(rampAccel, nitroAccel), *accel);
    } else {
        ApproachValueWithRamp(speed, self->targetSpeed, dt, &g_speedRampAbove.ramp, &rampAccel);
        *accel = MaxF(rampAccel, *accel);
    }
}

// Runs the vehicle's physics for one step. Each wheel on the ground holds the body up like a sprung strut. The
// weight on the wheels sets the grip, which is spent first on turning and then on the speed.
void StepVehicle(Vehicle* self, f32 dt)
{
    StepCollider(self, dt);
    TurnVehicleUpright(self, dt);
    // The struts: each has a spring and a damper that grow stronger the further it is pressed in
    f32 supportForce = 0.0f;
    u32 i;
    VehicleWheel* wheel;
    for (i = 0; i < VEHICLE_WHEEL_COUNT; i++) {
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
        // The strut, from the bottom of the wheel at rest to the bottom of one pressed all the way in
        s32 front = IsFrontWheel(i);
        wheelTop = wheel->strutTop->pos;
        wheelTop.z -= front ? self->frontWheelRadius : self->rearWheelRadius;
        TransformPointBetweenFrames(self, NULL, &wheelTop, &wheelTop);
        wheelRest = wheel->part->initialPos;
        wheelRest.z -= front ? self->frontWheelRadius : self->rearWheelRadius;
        TransformPointBetweenFrames(self, NULL, &wheelRest, &wheelRest);
        Vu0::Q(dir) = Vu0::Sub(Vu0::Q(wheelTop), Vu0::Q(wheelRest));
        f32 strutLength = NormalizeInto(dir, dir);
        // A wheel on the ground throws up particles, the more the faster the body moves over it, rolling or sliding
        ComputeObjectMotionInFrame(self, NULL, &wheel->contactPoint, &motion, NULL, NULL, NULL);
        u128 axis = Vu0::Q(wheel->contactNormal);
        u128 side = Vu0::Sub(Vu0::Q(motion), Vu0::MulX(axis, Vu0::Dot(Vu0::Q(motion), axis)));
        f32 groundSpeed = Vu0::ToFpuFloat(Vu0::Length(side));
        wheel->trailParticlesOwed += g_wheelTrailRange.Clamp(g_wheelTrailCurve.Eval(groundSpeed)) * dt;
        // How far the strut is pressed in, 0 to 1
        f32 compressionRaw = Vu0::ToFloat(Vu0::Dot(Vu0::Sub(Vu0::Q(wheel->contactPoint), Vu0::Q(wheelRest)),
                                                   Vu0::Q(dir))) / strutLength;
        f32 compression = ClampBetween(compressionRaw, 0.0f, 1.0f);
        f32 closingSpeed = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Sub(Vu0::Q(wheel->groundVelocity), Vu0::Q(motion)), Vu0::Q(dir)));
        f32 depth = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Sub(Vu0::Q(wheel->contactPoint), Vu0::Q(wheelRest)), Vu0::Q(dir)));
        f32 push = GetSuspensionDamping(closingSpeed, compression) + GetSuspensionSpring(depth, compression);
        if (push < 0.0f) {
            continue;
        }
        push *= self->mass;
        Vu0::Q(force) = Vu0::MulX(Vu0::Q(dir), Vu0::Scalar(push));
        Vu0::Q(torque) = Vu0::Cross(Vu0::Sub(Vu0::Q(wheel->contactPoint), Vu0::Q(self->worldPos)), Vu0::Q(force));
        Vu0::Set(accel, Vu0::DivX(Vu0::Q(force), Vu0::Scalar(self->mass)));
        ApplyColliderInverseInertia(self, &torque, &spin);
        AddColliderForce(self, &accel);
        AddColliderTorque(self, &spin);
        supportForce += Vu0::ToFloat(Vu0::Dot(Vu0::Q(force), Vu0::Q(self->rot.r[2])));
    }
    if (supportForce == 0.0f) {
        DampVehicleSpin(self, dt);
    }
    self->wheelLoad = ClampBetween(supportForce / (self->mass * g_fullWheelLoad), 0.0f, 1.0f);
    f32 grip = self->activeZone ? self->activeZone->grip : self->grip;
    // A nitro raises the grip for g_nitroBoostTime
    f32 boost = (g_gameClock.time - self->nitroTime) / g_nitroBoostTime;
    f32 gripLimit = MinF(g_gripLimitCap, grip * supportForce / self->mass);
    f32 gripScale = g_nitroGripRange.Clamp(g_nitroGripCurve.Eval(boost));
    if (self->pace > 1.0f) {
        gripScale *= self->pace * self->pace;
    }
    gripLimit *= gripScale;
    // Its velocity at the end of the step, in its own frame
    Vec4 nextVelocity;
    Vu0::Q(nextVelocity) = Vu0::MulAddX(Vu0::Vec::Of(self->velocity), Vu0::Vec::Of(self->acceleration),
                                        Vu0::Vec::ScalarInGpr(dt)).q;
    Vec4 localVelocity;
    Vu0::Q(localVelocity) = Vu0::RotateTransposed(self->rot, Vu0::Q(nextVelocity));
    // The torque that gives the spin the steering asks for at this speed, as far as the front wheels grip
    f32 wheelbase = self->wheels[VEHICLE_WHEEL_FRONT_RIGHT].part->initialPos.x
        - self->wheels[VEHICLE_WHEEL_REAR_RIGHT].part->initialPos.x;
    f32 steerFactor = ClampBetween(self->targetSpeed / self->maxSpeed, 0.0f, 1.0f);
    steerFactor *= g_unitRange.Clamp(g_steerSpeedCurve.Eval(localVelocity.x / self->maxSpeed));
    // The front wheels' speed to the side; over the wheelbase it is the rate they turn the vehicle at
    f32 frontSideSpeed = MinF(localVelocity.x, g_steerSpeedCap) * self->steerAngle;
    f32 steerRate = steerFactor * self->steerAngle;
    Vec4 localSpin;
    Vu0::Q(localSpin) = Vu0::RotateTransposed(self->rot, Vu0::Q(self->spin));
    f32 torqueArm = self->mass * fabsf(self->wheels[VEHICLE_WHEEL_FRONT_RIGHT].part->initialPos.x) / self->inertia.r[2].z;
    Vec4 localTorque;
    localTorque.x = localTorque.y = 0.0f;
    localTorque.z = ClampToMagnitude((frontSideSpeed / wheelbase + steerRate * g_steerRateGain - localSpin.z) / dt,
                                     torqueArm * gripLimit);
    f32 yawGripUsed = localTorque.z / torqueArm;
    Vec4 worldTorque;
    Vu0::Q(worldTorque) = Vu0::Rotate(self->rot, Vu0::Q(localTorque));
    gripLimit -= fabsf(yawGripUsed);
    AddColliderTorque(self, &worldTorque);
    // The velocity it wants: the target speed, less while it faces away from the target heading; or, on a
    // nitro, more than its top speed
    f32 boostedPace = g_nitroSpeedRange.Clamp(g_nitroSpeedCurve.Eval(boost)) * self->pace;
    f32 speedScale = MinF(g_nitroSpeedRange.hi, boostedPace) / self->pace;
    Vec4 heading;
    ComputePolarOffset(&heading, self->targetHeading, 1.0f, 0.0f);
    f32 alignFactor =
        g_headingAlignRange.Limit(g_headingAlignCurve.Eval(Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(heading),
                                                                                    Vu0::Q(self->rot.r[0])))));
    Vec4 wantedVelocity;
    Mat3 turnThisFrame;
    BuildAxisAngleMatrix(&g_unitZVector, (localSpin.z + localTorque.z * (dt * 0.5f)) * dt, &turnThisFrame);
    f32 speed;
    if (speedScale > 1.0f) {
        speed = speedScale * self->maxSpeed;
    } else {
        speed = speedScale * alignFactor * self->targetSpeed;
    }
    Vu0::Q(wantedVelocity) = Vu0::FromFloats(speed, 0.0f, 0.0f);
    Vu0::Q(wantedVelocity) = Vu0::RotateXyz(turnThisFrame, Vu0::Q(wantedVelocity));
    // The acceleration toward it, within the grip that is left or what the nitro adds. In a race the speed
    // is ramped
    f32 nitroAccel = g_nitroAccelRange.Limit(g_nitroAccelCurve.Eval(boost));
    Vec4 delta;
    Vec4 worldAccel;
    Vec4 localAccel;
    Vu0::Q(delta) = Vu0::DivX(Vu0::Sub(Vu0::Vec::Of(wantedVelocity), Vu0::Vec::Of(localVelocity)), Vu0::Vec::ScalarInGpr(dt)).q;
    delta.z = 0.0f;
    ClampVectorLength(&delta, &localAccel, MaxF(gripLimit, nitroAccel));
    if (self->targetSpeed != 0.0f && self->kind == VEHICLE_KIND_RACE) {
        LimitRaceAcceleration(self, localVelocity.x, nitroAccel, dt, &localAccel.x);
    }
    Vu0::Q(worldAccel) = Vu0::Rotate(self->rot, Vu0::Q(localAccel));
    AddColliderForce(self, &worldAccel);
    // The wheels throw up particles, the more the further its velocity is from the one it wants
    for (i = 0; i < VEHICLE_WHEEL_COUNT; i++) {
        wheel = &self->wheels[i];
        if (wheel->contactStamp == self->contactStamp) {
            wheel->spinParticlesOwed +=
                g_wheelSpinRange.Limit(g_wheelSpinCurve.Eval(Vu0::ToFloat(Vu0::Length(Vu0::Q(delta))) * dt)) * g_gameClock.dt;
        }
    }
    // The force acts below the center of mass, so it pitches the body
    Vec4 leverTorque;
    Vu0::Q(leverTorque) = Vu0::Cross(Vu0::MulX(Vu0::Q(self->rot.r[2]), Vu0::LoadScalarRef(g_forceLeverDrop)),
                                     Vu0::MulX(Vu0::Q(worldAccel), Vu0::LoadScalarRef(self->mass)));
    ApplyColliderInverseInertia(self, &leverTorque, &worldTorque);
    AddColliderTorque(self, &worldTorque);
}

// Returns the value nearest to x that is outside all the spans, or F32_MAX if there is none.
f32 FindNearestValueOutsideSpans(s32 count, ValueRange* spans, f32 x)
{
    if (!IsInsideAnyRange(count, spans, x)) {
        return x;
    }
    f32 bestDistance = F32_MAX;
    f32 best = F32_MAX;
    for (s32 i = 0; i < count; i++) {
        ValueRange* span = &spans[i];
        f32 distance = fabsf(x - span->lo);
        if (distance < bestDistance && !IsInsideAnyRange(count, spans, span->lo)) {
            best = span->lo;
            bestDistance = distance;
        }
        distance = fabsf(x - span->hi);
        if (distance < bestDistance && !IsInsideAnyRange(count, spans, span->hi)) {
            best = span->hi;
            bestDistance = distance;
        }
    }
    return best;
}

// Varies the pace of a rival a little every few seconds, around that of racePace for its progress in the race.
void UpdateVehiclePace(Vehicle* self)
{
    if (self != GetActiveControllable()) {
        self->pace = ApproachValueWithRamp(self->pace, self->paceTarget, g_gameClock.dt, &g_paceRamp.ramp, NULL);
        if (!(g_gameClock.time < self->paceChangeTime)) {
            s32 markersPassed = RACE_MARKERS_PER_LAP * (self->lap - 1) + self->currentMarker->index;
            f32 progress = ClampBetween((f32)markersPassed * RACE_PROGRESS_PER_MARKER, 0.0f, 1.0f);
            self->paceTarget = self->racePace.range.Limit(self->racePace.curve.Eval(progress));
            self->paceTarget += RandomFloatInRange(-0.05f, 0.05f);
            self->paceChangeTime = g_gameClock.time + g_paceChangeInterval.Random();
        }
    }
}

// Returns how far `to` is past `from` on a loop, the short way around; negative if it is behind.
f32 GetWrappedDifference(f32 loopLength, f32 to, f32 from)
{
    f32 difference = to - from;
    if (loopLength * 0.5f < difference) {
        difference -= loopLength;
    } else if (difference < loopLength * -0.5f) {
        difference += loopLength;
    }
    return difference;
}

// Whether the vehicle is ahead of the other in the race.
s32 IsVehicleAhead(Vehicle* self, Vehicle* other)
{
    s32 lead = self->lap - other->lap;
    if (lead > 0) {
        return 1;
    }
    if (lead < 0) {
        return 0;
    }
    lead = self->currentMarker->index - other->currentMarker->index;
    if (lead > 0) {
        return 1;
    }
    if (lead < 0) {
        return 0;
    }
    return GetWrappedDifference(self->pathLength, self->pathDistance, other->pathDistance) > 0.0f;
}

// Returns the side offset nearest the wanted one that is clear of the spans, as far toward it as the vehicle gets
// without crossing one. Returns the wanted one when the nearest clear one is off the track.
// Bug: a vehicle beyond the high end of a span does cross it when the offset nearest the wanted one is its low end.
static inline f32 FindClearSideOffset(Vehicle* self, f32 wanted, s32 spanCount, ValueRange* spans)
{
    f32 best = FindNearestValueOutsideSpans(spanCount, spans, wanted);
    // It stays on this side of a span between where it is and where it wants to be
    if (!IsInsideRange(&g_sideOffsetRange, best)) {
        best = wanted;
    } else {
        for (s32 i = 0; i < spanCount; i++) {
            ValueRange* blocker = &spans[i];
            if (self->sideOffset < best && self->sideOffset < blocker->lo && blocker->lo < best) {
                best = blocker->lo;
            } else if (best < self->sideOffset && blocker->hi < self->sideOffset && best < blocker->lo) {
                best = blocker->hi;
            }
        }
    }
    return best;
}

// Chooses how far to the side of the path the vehicle drives: on the racing line, or as near to it as it gets
// clear of the vehicles ahead of it, which it counts, without leaving the track.
void ChooseVehicleSideOffset(Vehicle* self, s32* aheadCount)
{
    Vehicle* vehicles[16];
    ValueRange spans[16];
    Vec4 pathPoint;
    Vec4 tangent;
    Vec4 sideDir;
    Vec4 rightEnd;
    Vec4 leftEnd;
    Vec4 linePoint;
    // The spans it keeps out of: around each vehicle ahead, the narrower the further away that one is, and off
    // the track on either side
    s32 vehicleCount = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_VEHICLE, NULL,
                                            ARRAY_COUNT(vehicles), vehicles);
    s32 count = 0;
    s32 spanCount = 0;
    for (s32 i = 0; i < vehicleCount; i++) {
        Vehicle* other = vehicles[i];
        if (other == self || other->path != self->path || IsVehicleAhead(self, other)) {
            continue;
        }
        count++;
        f32 distance = WrapModulo(other->pathDistance - self->pathDistance, other->pathLength);
        f32 halfWidth = g_avoidSpanRange.Limit(g_avoidSpanCurve.Eval(distance));
        if (halfWidth <= 0.0f) {
            continue;
        }
        ValueRange* span = &spans[spanCount++];
        span->lo = other->sideOffset - halfWidth;
        span->hi = other->sideOffset + halfWidth;
    }
    *aheadCount = count;
    ValueRange* span = &spans[spanCount++];
    span->lo = -1e6f;
    span->hi = -self->sideLimit;
    span = &spans[spanCount++];
    span->lo = self->sideLimit;
    span->hi = 1e6f;
    // Where the racing line crosses the track a little ahead
    PathCurve* curve = self->path->curve;
    curve->vt->timeAtLength(curve, self->pathDistance + g_pathLookAhead);  // the result is not used
    curve = self->path->curve;
    if (curve->vt->sampleAtLength) {
        curve->vt->sampleAtLength(curve, self->pathDistance + g_pathLookAhead, &pathPoint, &tangent);
    }
    Vu0::Q(sideDir) = Vu0::Normalize(Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(tangent)));
    Vu0::Q(rightEnd) = Vu0::MulAddX(Vu0::Q(pathPoint), Vu0::Q(sideDir), Vu0::LoadScalar(g_sideOffsetRange.lo));
    Vu0::Q(leftEnd) = Vu0::MulAddX(Vu0::Q(pathPoint), Vu0::Q(sideDir), Vu0::LoadScalar(g_sideOffsetRange.hi));
    FindPathCurvePointNearestSegment(self->racingLine->curve, &rightEnd, &leftEnd, &linePoint, NULL,
                                     &self->racingLineTime, NULL, self->racingLineTime);
    f32 lineOffset = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Sub(Vu0::Q(linePoint), Vu0::Q(pathPoint)), Vu0::Q(sideDir)));
    f32 wanted = ApproachValueWithRamp(self->sideTarget, lineOffset, g_gameClock.dt, &g_sideOffsetRamp, NULL);
    self->sideTarget = FindClearSideOffset(self, wanted, spanCount, spans);
}

// Drives along the path: heads for a point a little ahead at the chosen side offset, as fast as its pace,
// its zone and the bend ahead allow.
void AimVehicleAlongPath(Vehicle* self)
{
    Vec4 pathPoint;
    Vec4 tangent;
    Vec4 side;
    Vec4 toAim;
    if (self->path) {
        PathCurve* curve = self->path->curve;
        if (curve->vt->sampleAtLength) {
            curve->vt->sampleAtLength(curve, self->pathDistance + g_pathLookAhead, &pathPoint, &tangent);
        }
        Vu0::Q(side) = Vu0::Normalize(Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(tangent)));
        Vu0::Q(pathPoint) = Vu0::MulAddX(Vu0::Vec::Of(pathPoint), Vu0::Vec::Of(side), Vu0::Vec::LoadScalar(self->sideTarget)).q;
        Vu0::Q(toAim) = Vu0::Sub(Vu0::Q(pathPoint), Vu0::Q(self->pos));
        self->targetHeading = ArctangentOfRatio(toAim.y, toAim.x);
        // The path's direction further ahead shows the bend
        Vec4 probeTangent;
        curve = self->path->curve;
        if (curve->vt->sampleAtLength) {
            curve->vt->sampleAtLength(curve, self->pathDistance + g_pathLookAhead + g_turnProbeLength, NULL, &probeTangent);
        }
        f32 bendAngle = ComputeAngleBetweenVectors(&tangent, &probeTangent, NULL);
        self->targetSpeed = self->pace * self->maxSpeed;
        PathMarker* zone = self->activeZone;
        if (zone) {
            self->targetSpeed = MinF(zone->maxSpeed, self->targetSpeed);
        }
        // The speed at which the grip just holds it in the bend: sqrt(radius * grip * gravity)
        if (bendAngle > 0.0f) {
            f32 cornerSpeed = Fpu::Sqrt(g_cornerSpeedFactor[0] * (g_turnProbeLength / bendAngle) * self->grip * -self->gravity.z);
            if (cornerSpeed < self->targetSpeed) {
                self->targetSpeed = cornerSpeed;
            }
        }
    }
}

// Turns the front wheels toward the target heading, and all of them at the target speed.
void SteerVehicle(Vehicle* self)
{
    f32 heading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    f32 headingError = WrapAngle(self->targetHeading - heading);
    f32 wantedAngle = ClampToMagnitude(g_steerAngleGain * headingError, g_steerAngleLimit);
    self->steerAngle = ApproachAngleWithRamp(self->steerAngle, wantedAngle, g_gameClock.dt, &g_steerAngleRamp, NULL);
    for (u32 i = 0; i < VEHICLE_WHEEL_COUNT; i++) {
        VehicleWheel* wheel = &self->wheels[i];
        if (IsFrontWheel(i)) {
            wheel->turnRate = self->targetSpeed / self->frontWheelRadius;
        } else {
            wheel->turnRate = self->targetSpeed / self->rearWheelRadius;
        }
    }
}
