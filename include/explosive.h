// SPDX-License-Identifier: CC0-1.0
// the explosive (descriptor g_explosiveClass, 0x690 bytes), and its children: the
// explosive shots 0x3C (g_explosiveShotClass, 0x6F0 bytes), 0x3D and 0x3E (g_straightShotClass and
// g_homingShotClass, 0x710 bytes), whose methods are in movie_player.cpp, and 0x3F (ExplosiveHat,
// 0x6A0 bytes, explosive_hat.cpp). Once hit, touched or set off, an explosive waits for its blast
// time (blastTime) and blows (DetonateExplosive): it knocks back or pushes what is near, sets off
// the other explosives it reaches and scatters its debris, up to sixteen children of kind 0x27 (its
// start method).
#ifndef EXPLOSIVE_H
#define EXPLOSIVE_H

#include "collider.h"
#include "quadratic_curve.h"
#include "value_range.h"
struct Camera;          // camera.h

struct AnimationPlayer; // attachment.h
struct TriggeredEffect;    // transform_object.h
struct BufferedStream;

// A quadratic of the blast radius the scatter of an explosive's debris follows, on 16 bytes.
struct __attribute__((aligned(16))) ExplosiveCurve {
    QuadraticCurve poly;
    f32 unused;
};

typedef char check_ExplosiveCurve[sizeof(ExplosiveCurve) == 0x10 ? 1 : -1];

// A 0x30-byte entry of the table at aimSpotHits: an aim spot the explosive's last move passed into
// (RecordExplosiveAimSpotHits records it, AddExplosiveAimSpotContact makes a contact of it).
struct ExplosiveAimSpotHit {
    Vec4 point;             // where the move entered the spot's sphere
    Vec4 normal;            // the sphere's normal there
    f32 depth;              // point . normal, the contact's depth
    PlacedObject* key;      // the spot's owner object
};

typedef char check_ExplosiveAimSpotHit[sizeof(ExplosiveAimSpotHit) == 0x30 ? 1 : -1];

// Explosive::contactMode: which contacts set the explosive off (HandleExplosiveContact).
enum ExplosiveContactMode {
    EXPLOSIVE_CONTACT_ANY = 0,        // any contact, at the point it touched
    EXPLOSIVE_CONTACT_NEVER = 1,      // none (a notification or a strike still does)
    EXPLOSIVE_CONTACT_PLAYER = 2,     // only the active switched collider (Sly) or its parts
};

// Explosive::poseMode: the orientation RecordExplosiveHitPose records when the explosive is hit.
enum ExplosivePoseMode {
    EXPLOSIVE_POSE_FACE_HIT = 0,      // turned so its z axis points along the hit
    EXPLOSIVE_POSE_ALONG_VELOCITY = 1, // x along its velocity, z as close to up as it can be
    EXPLOSIVE_POSE_KEEP = 2,          // its own rotation
};

#define EXPLOSIVE_DEBRIS_CAPACITY 16        // Explosive::debris: the debris the blast scatters
struct Explosive : Collider {
    s32 contactMode;        // ExplosiveContactMode; 0 at set-up; a message of kind 10 starts the clock while it is 0
    f32 blastTime;          // FLT_MAX at set-up; the clock plus a delay (StartExplosiveCountdown)
    f32 settleSpeed;        // a speed: slower than it, or once the clock passes blastTime, the update method detonates it (DetonateExplosive)
    f32 blastRadius;        // 200.0
    f32 playerBlastRadius;  // 200.0
    s32 contactBlast;       // set, the blast reaches the parts in contact with it (CollectContactingParts); clear, the colliders in its radius
    f32 pushStrength;       // 800.0
    ValueRange massRange;   // 50.0, 5000.0
    f32 maxMass;            // 5000.0
    s32 debrisCount;        // the objects of debris (at most 16)
    Collider* debris[EXPLOSIVE_DEBRIS_CAPACITY]; // its children of CLASS_DEBRIS (Debris) that the start method found: the debris the blast scatters
    TriggeredEffect* memberGroup; // the member object or member group (CLASS_TRIGGERED_EFFECT_GROUP) under it, or 0 (FindOrGroupTriggeredEffects, the load method); DetonateExplosive sends it the blast
    f32 blastStrength;      // sent with the blast message to memberGroup
    ExplosiveCurve speedCurve;
    ValueRange speedRange;
    ExplosiveCurve spinCurve;
    ValueRange spinRange;
    s32 poseMode;           // ExplosivePoseMode: how RecordExplosiveHitPose takes the pose
    s32 poseRecorded;       // set by it (HandleExplosiveContact and RecordExplosiveHitPose do nothing while it is set)
    Vec4 hitPos;            // the position it was given when hit, or the object's own
                            // (RecordExplosiveHitPose); the center of its repulsion (DetonateExplosive)
    Mat3 hitRot;            // the orientation it records then
    Vec4 hitVelocity;       // the object's velocity then
    Vec4 hitAngularVelocity; // the object's angularVelocity then
    Collider* hitter;       // the object it was given
    s32 announceBlast;      // 1 at set-up
    s32 selectable;         // 1 at set-up
    s32 hitKind;            // the HitKind of its blast, HIT_KIND_KNOCKBACK at set-up
    SoundRecord* blastSound; // the blast's sound, made on first use (GetExplosiveBlastSound); the copy method copies the other's
    s32 tracksAimSpots;     // a bool script property: set, it records the aim spots its moves pass through as contacts (aimSpotHits)
    s32 aimSpotHitCount;
    ExplosiveAimSpotHit* aimSpotHits; // aimSpotHitCount of them (0xC0 bytes allocated when active)
};

struct ExplosiveShot;

typedef void (*ExplosiveShotLaunchFn)(ExplosiveShot* self, PlacedObject* anchor, Vec4* offset);

// CLASS_EXPLOSIVE_SHOT's descriptor: Collider's slots, then two of its own.
struct ExplosiveShotDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    ExplosiveShotLaunchFn launch;   // head for a point in an object's frame (LaunchExplosiveShot, LaunchStraightShot, LaunchHomingShot)
    void* reservedSlot;             // 0 in this class and its two subclasses; nothing calls it
};

// the explosive shot: an explosive an object pool fires (LaunchChosenPoolObject). The launch hands
// it a target object and point (anchorObject, anchorOffset) and starts its linked animation; while
// ready it faces its velocity. It ignores contacts with the launcher's root (allowedContact) and
// with up to four object ids and four object kinds (TestExplosiveShotIgnoresContact).
#define SHOT_IGNORED_ID_CAPACITY 4          // ExplosiveShot::ignoredIds
#define SHOT_IGNORED_KIND_CAPACITY 4        // ExplosiveShot::ignoredKinds
struct ExplosiveShot : Explosive {
    f32 initialSpeed;       // a launch speed: Carmelita launches a straight shot at it (LaunchPoolItemAtTarget); the Mz. Ruby boss sets it too (mz_ruby_boss.cpp)
    PlacedObject* anchorObject; // the target object the launch gives (none for a point in the world); a homing shot (0x3E) flies to its frame
    Vec4 anchorOffset;      // the target point the launch gives, in anchorObject's frame (in the world without one)
    Animation* animation;   // the animation slot 0x130 starts into animationPlayer
    AnimationPlayer* animationPlayer; // the player of that animation; given back by the unregister method (StopAnimationPlayer)
    s32 ready;              // 1 at set-up (the init method); while set it faces its velocity (the move and launch methods)
    s32 ignoredIdCount;     // the ids in ignoredIds
    s32 ignoredIds[SHOT_IGNORED_ID_CAPACITY]; // ids of objects it ignores (AddShotIgnoredId, TestExplosiveShotIgnoresContact)
    s32 ignoredKindCount;   // the kinds in ignoredKinds
    s32 ignoredKinds[SHOT_IGNORED_KIND_CAPACITY]; // object kinds it ignores (AddShotIgnoredKind, TestExplosiveShotIgnoresContact)
    PlacedObject* allowedContact; // an object it always ignores (TestExplosiveShotIgnoresContact); a pool launching it sets the launcher's root (LaunchChosenPoolObject)
    u8 reserved3[8];

    const ExplosiveShotDescriptor* descriptor() const { return (const ExplosiveShotDescriptor*)desc; }
};

// CLASS_STRAIGHT_SHOT and CLASS_HOMING_SHOT share this layout. The straight shot (0x3D) flies
// without gravity and steers its velocity toward goalVelocity, its acceleration at most turnRate
// (StepStraightShot). The homing shot (0x3E) flies a Hermite curve to its target's frame and
// arrives at arrivalTime with goalVelocity (MoveHomingShot).
struct SteeredShot : ExplosiveShot {
    f32 glideSpeed;         // 0x3D: the speed of the velocity it keeps (LaunchStraightShot); 0x3E: the seconds from launch to arrival, unused when not positive (LaunchHomingShot)
    f32 turnRate;           // a maximum acceleration: a straight shot's toward goalVelocity (StepStraightShot); a homing shot launched without an
                            // arrival delay works its arrival time out from it (LaunchHomingShot)
    f32 bankScale;          // the weight of the sideways acceleration in the up hint a homing shot's rotation is
                            // built from (with the world's gravity negated; MoveHomingShot)
    f32 arrivalTime;        // the clock time a homing shot reaches its target (LaunchHomingShot); it coasts after
    Vec4 goalVelocity;     // the velocity a straight shot keeps; the velocity a homing shot arrives with (the end velocity of its Hermite move)
};

// CLASS_EXPLOSIVE_HAT (g_explosiveHatClass), the Mine power-up's explosive hat (Player::mine, link
// 0x192): a 0x3B blast that DropPlayerExplosiveHat drops from the place of the cap Sly wears
// [inference: the Explosive Hat page]; it spins and drifts forward until it touches something
// (StepExplosiveHat), and blows as an explosive does when set off.
struct ExplosiveHat : Explosive {
    f32 startTime;          // the clock when DropPlayerExplosiveHat dropped it; its steering gains grow over the first quarter second
    s32 running;            // 1 from the drop until it touches something (StopExplosiveHat, HandleExplosiveHatNotification)
    u8 reserved[8];
};

typedef char check_Explosive[sizeof(Explosive) == 0x690 ? 1 : -1];
typedef char check_ExplosiveShot[sizeof(ExplosiveShot) == 0x6F0 ? 1 : -1];
typedef char check_ExplosiveShotDescriptor[sizeof(ExplosiveShotDescriptor) == 0x138 ? 1 : -1];
typedef char check_SteeredShot[sizeof(SteeredShot) == 0x710 ? 1 : -1];
typedef char check_ExplosiveHat[sizeof(ExplosiveHat) == 0x6A0 ? 1 : -1];

#endif
