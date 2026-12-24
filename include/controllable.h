// SPDX-License-Identifier: CC0-1.0
// Controllable (descriptor g_controllableClass), what the player's pad can be handed to: the base of the characters
// (character.h) and of the machines Sly works (turret.h, vault.h, swamp_skiff.h, vehicle.h and the others).
#ifndef CONTROLLABLE_H
#define CONTROLLABLE_H

#include "collider.h"
#include "shapes.h"

struct Animation;           // animation.h
struct Controllable;
struct Effect;              // effect.h
struct HitRequest;          // hit_request.h
struct PadRecord;           // pad_record.h
struct PlayingSound;        // playing_sound.h
struct SequencePermissions; // step_sequence.h
struct StepSequence;        // step_sequence.h

#define CHARM_DISPLAY_COUNT 3           // one per charm count, 0 to 2
#define KEY_TRAIL_SOURCE_CAPACITY 4
#define KEY_EFFECT_CAPACITY 9           // the keys that can fly in one key scene

// How a controllable collects things: where pickups and clue bottles fly to, the Lucky Charms it
// wears and the treasure keys it takes. The pickups ask the active controllable's
// (GetActivePickupCollector); the vault and Mz. Ruby's dodge collider copy the player's.
struct PickupCollector {
    s32 pickupReachActive;      // it collects pickups and clue bottles; cleared while it is hurt, and while the
                                // hover blaster is parked or the van's turret is off
    PlacedObject* charmAnchor;  // where the charms hang: an awarded one orbits it, a lost one drops from it
    PlacedObject* charmDisplays[CHARM_DISPLAY_COUNT]; // what it wears for each charm count; UpdateControllable shows one
    f32 pickupReachRadius;      // how near pickupReachObject a pickup must come to be collected
    PlacedObject* pickupReachObject; // where pickups fly to: itself, or the character a turret or a vehicle carries
    PlacedObject* trailSources[KEY_TRAIL_SOURCE_CAPACITY]; // the objects that hold the key; the key trail
                                                           // follows the first attached one
    Effect* keysInFlight[KEY_EFFECT_CAPACITY]; // the first keyInFlightCount; each is cleared as it ends
    s32 keyInFlightCount;
    Quad16 keyTrailPoint;       // the point where the key trail ended last frame; zero when a new trail starts
    Animation* keyAnimation;    // the clip of collecting a key; its ANIMATION_MARKER_KEYS_RETURN_END times the key's flight
};
typedef char check_PickupCollector[sizeof(PickupCollector) == 0x80 ? 1 : -1];

// The types of the methods Controllable adds.
typedef void (*ControllableFn)(Controllable* self);
typedef void (*ControllableModeFn)(Controllable* self, s32 mode);
typedef void (*ControllableActivationFn)(Controllable* self, s32 active, Controllable* other);
typedef void (*ControllableControlFn)(Controllable* self, PadRecord* pad, f32 dt);
typedef s32 (*ControllableTestFn)(Controllable* self);
typedef s32 (*ControllableHitKindFn)(Controllable* self, s32 kind);
typedef s32 (*ControllableHitFn)(Controllable* self, HitRequest* request);
typedef void (*ControllableKeySceneFn)(Controllable* self, s32 mode, PlacedObject* other);
typedef void (*ControllableSequencePermissionFn)(Controllable* self, StepSequence* sequence, SequencePermissions* permissions);
typedef void (*ControllableSequenceFn)(Controllable* self, StepSequence* sequence);
typedef Controllable* (*ControllableTargetFn)(Controllable* self);

// What a controllable's getHitPhase method answers.
enum HitPhase {
    HIT_PHASE_NONE = 0,     // not hit
    HIT_PHASE_HURT = 1,     // taking a hit it recovers from (the player also while his Lucky Charm's pulse lasts)
    HIT_PHASE_DOWN = 2,     // going down: the player's death knockdowns, an agent defeated
};

// What starts a key scene (the startKeyScene method).
enum KeySceneStart {
    KEY_SCENE_START_COLLECTED = 0,  // a treasure key was collected and flies in
    KEY_SCENE_START_UNUSED = 1,
};

// Controllable::keySceneMode.
enum KeySceneMode {
    KEY_SCENE_MODE_NONE = 0,
    KEY_SCENE_MODE_COLLECTING = 1,  // the key flies in, leaving a trail
    KEY_SCENE_MODE_UNUSED = 2,
    KEY_SCENE_MODE_UNLOCKING = 3,   // the player opens a lock with the key, leaving a trail
};

// The methods Controllable adds.
#define CONTROLLABLE_DESCRIPTOR_SLOTS \
    ControllableActivationFn handleActivation; /* it became (1) or stopped being (0) the active one; other is the one it takes over from or hands over to */ \
    ControllableControlFn control;      /* read the pad, each frame while it is the active one */ \
    ControllableTestFn isCameraFree;    /* whether the player may move the camera */ \
    ControllableHitKindFn isImmuneToHit; /* whether a hit of this HitKind leaves it alone */ \
    ControllableHitFn applyHit;         /* take a hit; returns 0 when it refuses or, for Sly, when the hit costs nothing */ \
    ControllableTestFn getHitPhase;     /* its HitPhase */ \
    ControllableKeySceneFn startKeyScene; /* start a key scene for a KeySceneStart */ \
    ControllableModeFn setKeySceneMode; /* enter a KeySceneMode */ \
    ControllableFn finishHit;           /* recover from a hit: a Lucky Charm is lost */ \
    ControllableSequencePermissionFn getSequencePermissions; /* what a step sequence may do now */ \
    ControllableSequenceFn showSequence; /* show a step sequence's text */ \
    ControllableTargetFn getEnemyTarget; /* what enemies hunt while it is active: itself, or the character a turret covers */

// The descriptor of Controllable and of the controllables with no slots of their own.
struct ControllableDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    CONTROLLABLE_DESCRIPTOR_SLOTS
};

// A body the player's pad can be handed to. The enabled ones are listed (AddToControllableList) and
// at most one is active: it reads the pad, the camera follows it, the pickups come to it and the
// guards hunt it. Agents start disabled.
struct Controllable : Collider {
    s32 enabled;            // whether it may be made the active one (SetControllableEnabled)
    s32 holdFocus;          // the camera stays on focusPoint
    Vec4 focusPoint;        // the point the camera last looked at
    f32 splashTime;         // the clock of the last ripple it made in a liquid (SpawnLiquidSplashes)
    PlayingSound* splashSound; // the sound of the liquid it is in
    PickupCollector collector;
    s32 keySceneMode;       // a KeySceneMode
    PlacedObject* charmLossObject; // the broken charm that drops from charmAnchor when a hit costs one
    u8 reserved[8];

    const ControllableDescriptor* descriptor() const { return (const ControllableDescriptor*)desc; }
};

typedef char check_Controllable[sizeof(Controllable) == 0x610 ? 1 : -1];
typedef char check_ControllableDescriptor[sizeof(ControllableDescriptor) == 0x160 ? 1 : -1];

#endif
