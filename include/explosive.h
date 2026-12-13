// SPDX-License-Identifier: CC0-1.0
// Class 0x3B, the explosive (descriptor g_explosiveClass, 0x690 bytes), and its children 0x3C (g_contactListObjectClass, 0x6F0
// bytes, movie_player.cpp) and 0x3F (ExplosiveHat, 0x6A0 bytes, explosive_hat.cpp). Once hit, touched or set off, an explosive
// waits for its blast time (+0x554) and blows (DetonateExplosive): it knocks back or pushes what is near, sets off the other
// explosives it reaches and scatters its debris, up to sixteen children of kind 0x27 (its start method). Written for this
// project from what retail's code does (matching/config/us/classes.tsv).
#ifndef EXPLOSIVE_H
#define EXPLOSIVE_H

#include "collider.h"
#include "time_polynomial.h"
#include "value_range.h"

struct AnimationPlayer; // attachment.h
struct MemberObject;    // class 0x77 (transform_object.h)
struct BufferedStream;

// A quadratic of the blast radius the scatter of an explosive's debris follows, on 16 bytes.
struct __attribute__((aligned(16))) ExplosiveCurve {
    TimePolynomial poly;    // 0x00
    f32 unused0C;           // 0x0C
};

typedef char check_ExplosiveCurve[sizeof(ExplosiveCurve) == 0x10 ? 1 : -1];

// A 0x30-byte entry of the table at +0x68C: an aim spot the explosive's last move passed into
// (RecordExplosiveAimSpotHits records it, AddExplosiveAimSpotContact makes a contact of it).
struct ExplosiveAimSpotHit {
    Vec4 point;             // 0x00: where the move entered the spot's sphere
    Vec4 normal;            // 0x10: the sphere's normal there
    f32 depth;              // 0x20: point . normal, the contact's depth
    PlacedObject* key;      // 0x24: the spot's owner object
    u8 pad28[8];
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

struct Explosive : Collider {
    s32 contactMode;        // 0x550: ExplosiveContactMode; 0 at set-up; a message of kind 10 starts the clock while it is 0
    f32 blastTime;          // 0x554: FLT_MAX at set-up; the clock plus a delay (StartExplosiveCountdown)
    f32 settleSpeed;        // 0x558: a speed: slower than it, or once the clock passes blastTime, the update method detonates it (DetonateExplosive)
    f32 blastRadius;        // 0x55C: 200.0
    f32 playerBlastRadius;  // 0x560: 200.0
    s32 contactBlast;       // 0x564: set, the blast reaches the parts in contact with it (CollectContactingParts); clear, the colliders in its radius
    f32 pushStrength;       // 0x568: 800.0
    ValueRange massRange;   // 0x56C: 50.0, 5000.0
    f32 maxMass;            // 0x574: 5000.0
    s32 debrisCount;        // 0x578: the objects of debris (at most 16)
    Collider* debris[16];   // 0x57C: its children of class 0x27 (TimedStateObject) that the start method found: the debris the blast scatters
    MemberObject* memberGroup; // 0x5BC: the member object (class 0x77) or member group (class 0x78) under it, or 0 (FindOrBuildMemberGroup, the load method); DetonateExplosive sends it the blast
    f32 blastStrength;      // 0x5C0: sent with the blast message to memberGroup
    u8 pad5C4[0x5D0 - 0x5C4];
    ExplosiveCurve speedCurve; // 0x5D0
    ValueRange speedRange;  // 0x5E0
    u8 pad5E8[0x5F0 - 0x5E8];
    ExplosiveCurve spinCurve; // 0x5F0
    ValueRange spinRange;   // 0x600
    s32 poseMode;           // 0x608: ExplosivePoseMode: how RecordExplosiveHitPose takes the pose
    s32 poseRecorded;       // 0x60C: set by it (HandleExplosiveContact and RecordExplosiveHitPose do nothing while it is set)
    Vec4 hitPos;            // 0x610: the position it was given when hit, or the object's own
                            // (RecordExplosiveHitPose); the center of its repulsion (DetonateExplosive)
    Mat3 hitRot;            // 0x620: the orientation it records then
    Vec4 hitVelocity;       // 0x650: the object's velocity then
    Vec4 hitAngularVelocity; // 0x660: the object's angularVelocity then
    Collider* hitter;       // 0x670: the object it was given
    s32 announceBlast;      // 0x674: 1 at set-up
    s32 selectable;         // 0x678: 1 at set-up
    s32 hitKind;            // 0x67C: the HitKind of its blast, HIT_KIND_KNOCKBACK at set-up
    SoundRecord* blastSound; // 0x680: the blast's sound, made on first use (GetExplosiveBlastSound); the copy method copies the other's
    s32 tracksAimSpots;     // 0x684: a bool script property: set, it records the aim spots its moves pass through as contacts (aimSpotHits)
    s32 aimSpotHitCount;    // 0x688
    ExplosiveAimSpotHit* aimSpotHits; // 0x68C: aimSpotHitCount of them (0xC0 bytes allocated when active)
};

// The movie player's object (movie_player.cpp): the lists of objects it asks about (its
// ignores-contact test), the movie's data (+0x6B4) and a flag.
struct ContactListObject : Explosive {
    f32 initialSpeed;       // 0x690: the speed a target follower launches a glider (class 0x3D) at (LaunchPoolItemAtTarget)
    PlacedObject* anchorObject; // 0x694
    u8 pad698[0x6A0 - 0x698];
    Vec4 anchorOffset;      // 0x6A0
    Animation* animation;   // 0x6B0: the animation slot 0x130 starts into animationPlayer
    AnimationPlayer* animationPlayer; // 0x6B4: given back by the unregister method (StopAnimationPlayer)
    s32 ready;              // 0x6B8: 1 at set-up (the init method); the move method tests it
    s32 acceptedIdCount;    // 0x6BC: the objects of acceptedIds
    s32 acceptedIds[4];     // 0x6C0: their ids: objects it ignores (AddContactListId, TestContactListIgnoresContact)
    s32 acceptedKindCount;  // 0x6D0: the ids of acceptedKinds
    s32 acceptedKinds[4];   // 0x6D4: object kinds it ignores (AddContactListKind)
    PlacedObject* allowedContact; // 0x6E4: an object it always ignores (TestContactListIgnoresContact); a pool launching it sets the launcher's root (LaunchChosenPoolObject)
    u8 pad6E8[0x6F0 - 0x6E8];
};

// Class 0x3D, a contact-list object without gravity that keeps a velocity of its own.
struct ContactListGlider : ContactListObject {
    f32 glideSpeed;         // 0x6F0: the speed of the velocity it keeps (LaunchContactListObjectWithoutGravity)
    f32 turnRate;           // 0x6F4: how fast it turns to that velocity (StepContactListObjectWithoutGravity)
    f32 bankScale;          // 0x6F8: the weight of the sideways acceleration in the up hint its rotation is
                            // built from (with the world's gravity negated; MoveTimedContactListObject)
    f32 arrivalTime;
    Vec4 goalVelocity;     // 0x700: the velocity it keeps (the end velocity of its Hermite move)
};

// Class 0x3F (g_explosiveHatClass), the Mine power-up's explosive hat (Player::mine, link 0x192): a
// 0x3B blast that DropPlayerExplosiveHat drops from the place of the cap Sly wears [inference: the
// Explosive Hat page]; it spins and drifts forward until it touches something (StepExplosiveHat),
// and blows as a 0x3B object does when set off.
struct ExplosiveHat : Explosive {
    f32 startTime;          // 0x690: the clock when DropPlayerExplosiveHat dropped it; its steering gains grow over the first quarter second
    s32 running;            // 0x694: 1 from the drop until it touches something (StopExplosiveHat, HandleExplosiveHatNotification)
    u8 pad698[0x6A0 - 0x698];
};

typedef char check_Explosive[sizeof(Explosive) == 0x690 ? 1 : -1];
typedef char check_ContactListObject[sizeof(ContactListObject) == 0x6F0 ? 1 : -1];
typedef char check_ContactListGlider[sizeof(ContactListGlider) == 0x710 ? 1 : -1];
typedef char check_ExplosiveHat[sizeof(ExplosiveHat) == 0x6A0 ? 1 : -1];

void InitExplosive(Explosive* self);                                  // init method
void CopyExplosive(Explosive* self, Explosive* other);         // copy method
void LoadExplosive(Explosive* self, BufferedStream* stream);          // load method
void StartExplosive(Explosive* self);                                 // start method
void AddExplosiveAimSpotContact(Explosive* self, void* key, s32 unusedCount, s32 unusedNodes, s32 unusedLast, void* result); // collide-with-object method
void HandleExplosiveContact(Explosive* self, BodyContact* contact, s32 kind); // contact-value method
void InitContactListObject(ContactListObject* self);                                // init method
void LoadContactListObject(ContactListObject* self, BufferedStream* stream);        // load method
void UnregisterContactListObject(ContactListObject* self);                          // unregister method
void MoveContactListObject(ContactListObject* self, s32 flag, f32 x);               // move method
void ApplyContactListAttachments(ContactListObject* self, void* in1, void* in2);    // transform method
s32 TestContactListIgnoresContact(ContactListObject* self, void* key);              // ignores-contact test
s32 TestExplosiveHatIgnoresContact(ExplosiveHat* self, Collider* value);            // ignores-contact test
void StopExplosiveHat(ExplosiveHat* self, BodyContact* pair, s32 kind);             // contact-value method

#endif
