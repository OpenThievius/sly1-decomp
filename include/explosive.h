// SPDX-License-Identifier: CC0-1.0
// The explosives (Explosive, explosive.cpp), the shots that blow up where they hit (ExplosiveShot,
// SteeredShot, explosive_shot.cpp) and the explosive hat of Sly's Mine move (ExplosiveHat,
// explosive_hat.cpp).
#ifndef EXPLOSIVE_H
#define EXPLOSIVE_H

#include "collider.h"
#include "shapes.h"
#include "value_range.h"

struct Camera;          // camera.h
struct AnimationPlayer; // pose_source.h
struct TriggeredEffect; // triggered_effect.h
struct BufferedStream;

// An aim spot that the explosive's last move went through.
struct ExplosiveAimSpotHit {
    Vec4 point;             // where the move entered the spot's sphere
    Vec4 normal;            // the sphere's normal there
    f32 depth;              // the point along the normal
    PlacedObject* object;   // the collider the spot is on
};

typedef char check_ExplosiveAimSpotHit[sizeof(ExplosiveAimSpotHit) == 0x30 ? 1 : -1];

// Which contacts set an explosive off (Explosive::contactMode).
enum ExplosiveContactMode {
    EXPLOSIVE_CONTACT_ANY = 0,
    EXPLOSIVE_CONTACT_NEVER = 1,
    EXPLOSIVE_CONTACT_PLAYER = 2,
};

// How an explosive is turned when it blows up (Explosive::poseMode).
enum ExplosivePoseMode {
    EXPLOSIVE_POSE_FACE_HIT = 0,        // its z axis along the hit
    EXPLOSIVE_POSE_ALONG_VELOCITY = 1,  // its x axis along its velocity
    EXPLOSIVE_POSE_KEEP = 2,
};

#define EXPLOSIVE_DEBRIS_CAPACITY 16

struct Explosive : Collider {
    s32 contactMode;        // ExplosiveContactMode
    f32 blastTime;          // when it blows; TIME_NEVER until something sets it off or gives it a lifetime
    f32 settleSpeed;        // slower than this, it blows
    f32 blastRadius;
    f32 playerBlastRadius;  // the same for what the player controls
    s32 contactBlast;       // the blast reaches only what touches it, not all within the radius
    f32 pushStrength;       // the speed the blast gives a light object next to it
    ValueRange massRange;   // the mass that counts for the push is kept within it
    f32 maxMass;            // an object as heavy as this is not pushed
    s32 debrisCount;
    Collider* debris[EXPLOSIVE_DEBRIS_CAPACITY]; // its children the blast scatters
    TriggeredEffect* blastEffect; // the effects of the blast
    f32 blastEffectScale;
    PaddedQuadratic debrisSpeedCurve; // the debris's top speed and spin by the blast radius
    ValueRange debrisSpeedRange;
    PaddedQuadratic debrisSpinCurve;
    ValueRange debrisSpinRange;
    s32 poseMode;           // ExplosivePoseMode
    s32 hitRecorded;        // the fields from hitPos to hitter hold its first hit
    Vec4 hitPos;
    Mat3 hitRot;
    Vec4 hitVelocity;
    Vec4 hitAngularVelocity;
    Collider* hitter;       // what set it off, if it was a contact
    s32 announceBlast;      // the blast makes its effects and its sound
    s32 selectable;         // an object pool can choose it to launch
    s32 hitKind;            // the HitKind of its blast
    SoundParams* blastSound; // made on first use (GetExplosiveBlastSound)
    s32 tracksAimSpots;     // it hits the aim spots its moves go through
    s32 aimSpotHitCount;
    ExplosiveAimSpotHit* aimSpotHits;
};

struct ExplosiveShot;

typedef void (*ExplosiveShotLaunchFn)(ExplosiveShot* self, PlacedObject* anchor, Vec4* offset);

struct ExplosiveShotDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    ExplosiveShotLaunchFn launch;   // sets off toward a point in an object's frame
    void* reservedSlot;             // unused
};

// What a shot passes through: object ids and object kinds.
#define SHOT_IGNORED_ID_CAPACITY 4
#define SHOT_IGNORED_KIND_CAPACITY 4

// A shot that an object pool launches.
struct ExplosiveShot : Explosive {
    f32 initialSpeed;       // the speed a straight or homing shot leaves its object pool at, unless the pool sets one
    PlacedObject* anchorObject; // the target, or none for a point in the world
    Vec4 anchorOffset;      // the point aimed at, in the target's frame
    Animation* animation;   // played from the launch on
    AnimationPlayer* animationPlayer;
    s32 facesVelocity;      // it is kept turned the way it flies
    s32 ignoredIdCount;
    s32 ignoredIds[SHOT_IGNORED_ID_CAPACITY];
    s32 ignoredKindCount;
    s32 ignoredKinds[SHOT_IGNORED_KIND_CAPACITY];
    PlacedObject* launcher; // what fired it, which it passes through as well
    u8 reserved3[8];

    const ExplosiveShotDescriptor* descriptor() const { return (const ExplosiveShotDescriptor*)desc; }
};

// The straight shot (CLASS_STRAIGHT_SHOT), which flies without gravity and is steered toward goalVelocity; and the
// homing shot (CLASS_HOMING_SHOT), which flies a curve into its target.
struct SteeredShot : ExplosiveShot {
    union {
        f32 glideSpeed;     // a straight shot: the speed it settles at
        f32 flightTime;     // a homing shot: the seconds to its target, or 0 to go by maxAcceleration
    };
    f32 maxAcceleration;    // a straight shot: the most acceleration it steers with; a homing shot without a
                            // flightTime: the most speed it is to arrive with (LaunchHomingShot)
    f32 bankScale;          // how much a homing shot leans into its curve
    f32 arrivalTime;        // when a homing shot reaches its target; it coasts from then on
    Vec4 goalVelocity;      // the velocity a straight shot keeps, or a homing shot arrives with
};

// The explosive hat Sly drops with the Mine move.
struct ExplosiveHat : Explosive {
    f32 startTime;          // when it was dropped
    s32 spinning;           // it spins and drifts forward, until it touches something
    u8 reserved[8];
};

typedef char check_Explosive[sizeof(Explosive) == 0x690 ? 1 : -1];
typedef char check_ExplosiveShot[sizeof(ExplosiveShot) == 0x6F0 ? 1 : -1];
typedef char check_ExplosiveShotDescriptor[sizeof(ExplosiveShotDescriptor) == 0x138 ? 1 : -1];
typedef char check_SteeredShot[sizeof(SteeredShot) == 0x710 ? 1 : -1];
typedef char check_ExplosiveHat[sizeof(ExplosiveHat) == 0x6A0 ? 1 : -1];

#endif
