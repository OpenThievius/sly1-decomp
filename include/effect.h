// SPDX-License-Identifier: CC0-1.0
// The effects: short-lived things that each show an object, moved, sized and faded by curves over their
// life, or a beam. An effect system (EffectSystem, effect_system.h) keeps, moves, updates and draws them.
// What an effect does is up to its kind, whose methods CreateEffect gives it.
// They are made one at a time by the code that needs them, or in numbers from an effect spawner's
// settings (SpawnEffects, effect_spawner.h). Particles are a system of their own (particle_system.h).
#ifndef EFFECT_H
#define EFFECT_H

#include "common.h"
#include "placed_object.h"
#include "shapes.h"

struct Camera;
struct Collider;
struct Effect;
struct EffectSystem;
struct Oscillator;
struct SpawnSettings;
struct TriggeredEffect;

// The phases of a dashed outline.
enum DashedOutlinePhase {
    DASHED_OUTLINE_UNSTARTED = -1,
    DASHED_OUTLINE_FADE_IN = 0,         // 0.25 s
    DASHED_OUTLINE_STEADY = 1,          // until it is told to fade out
    DASHED_OUTLINE_FADE_OUT = 2,        // 0.5 s, then it ends
};

// The kinds of effects. There is no kind 1.
enum EffectKind {
    EFFECT_KIND_BASIC = 0,
    EFFECT_KIND_DROPLET = 2,            // a drop of water that splashes up and falls back
    EFFECT_KIND_BUBBLE = 3,             // rises through a liquid, wobbling
    EFFECT_KIND_RIPPLE = 4,             // a ring that spreads on a liquid's surface
    EFFECT_KIND_GROWING = 5,
    EFFECT_KIND_SHRINKING_FALL = 6,
    EFFECT_KIND_DROPPING = 7,
    EFFECT_KIND_SPARK = 8,              // a short beam along its velocity
    EFFECT_KIND_SCALED = 9,
    EFFECT_KIND_TRAIL_SEGMENT = 10,     // a piece of the trail behind an effect or an object
    EFFECT_KIND_BLAST = 11,             // an explosion's flash, which leaves smoke
    EFFECT_KIND_SMOKE = 12,             // a puff of smoke
    EFFECT_KIND_WIDE_TRAIL_SEGMENT = 13,
    EFFECT_KIND_SHORT_DROPLET = 14,
    EFFECT_KIND_FLASH_EMITTER = 15,     // goes around an object and flashes toward the camera
    EFFECT_KIND_COLLECT_FLIGHT = 16,    // flies a collected coin, extra life or clue bottle to its place on the screen
    EFFECT_KIND_LONG_SPARK = 17,
    EFFECT_KIND_DASHED_OUTLINE = 18,    // the dashes around what the Binocucom can mark
    EFFECT_KIND_SPLATTER = 19,          // a blob of goo, lava or water that leaves a stain where it hits
    EFFECT_KIND_HIT_MARK = 20,          // a stain or a stuck piece, held on the object hit
    EFFECT_KIND_TUMBLING = 21,          // a flat piece that flutters and sticks where it hits
    EFFECT_KIND_RAY = 22,               // a beam to the first collider in its way
    EFFECT_KIND_SHARD = 23,             // a fast piece that may bounce, or strike what it hits
    EFFECT_KIND_DEBRIS = 24,            // a spinning piece that bounces about: what is left of broken things
    EFFECT_KIND_GLINT = 25,             // the glint of a pickup
    EFFECT_KIND_KEY_FLIGHT = 26,        // flies a key between Sly and the lock it opens
    EFFECT_KIND_TRAIL_EMITTER = 27,     // a piece that triggers another effect along its way
};

// What a trail segment's far end follows (Effect::anchor).
enum TrailAnchor {
    TRAIL_ANCHOR_FIXED = 0,             // nothing: it is a point of its own (prevPos)
    TRAIL_ANCHOR_EFFECT = 1,            // an effect (anchorEffect)
    TRAIL_ANCHOR_OBJECT = 2,            // a placed object (anchorObject)
    TRAIL_ANCHOR_NEXT_SEGMENT = 3,      // the segment laid after it (anchorEffect)
};

// The methods of an effect kind.
struct EffectMethods {
    void (*init)(Effect* self, const Vec4* pos, f32 scale, Collider* target);     // sets it up, right after CreateEffect
    void (*applySpawnSettings)(Effect* self, SpawnSettings* settings);      // takes what a spawner's settings hold for the kind
    void (*release)(Effect* self);                                          // when the last use of it goes
    void (*move)(Effect* self, f32 dt);
    void (*update)(Effect* self, f32 dt);
    void (*draw)(Effect* self, Camera* camera);
    void (*checkTarget)(Effect* self, s32 inside);                          // told every frame whether it is inside its target
    s32 (*handleContact)(Effect* self, PlacedObject* other, Vec4* point, Vec4* normal); // returns whether it accepts the contact
};

// Where a collected thing flies to (EFFECT_KIND_COLLECT_FLIGHT). The points and velocities are on the screen:
// x and y from -1 to 1, z the depth.
struct CollectFlightParams {
    Vec4 endPoint;
    Vec4 endVelocity;
    Vec4 minStartVelocity;          // it starts with a random velocity between these two
    Vec4 maxStartVelocity;
    Vec4 spinAxis;
    PaddedQuadratic sizeCurve;
    void (*onArrive)(void* source); // hands the player what was collected
    u8 reserved[12];
};

struct Effect {
    const EffectMethods* vt;
    s32 kind;                       // EffectKind
    s32 uses;                       // freed when the last one goes (ReleaseEffect)
    EffectSystem* system;           // whose list it is in
    Effect* next;
    Effect* prev;
    f32 start;                      // the game time it starts
    f32 life;                       // in seconds
    BaseObject* object;             // what it shows
    Collider* target;               // the body it ends in (a droplet's liquid), or leaves (a bubble's)
    u8 reserved0[8];
    PaddedQuadratic sizeCurve;      // quadratics of the fraction of its life gone
    PaddedQuadratic alphaCurve;
    Mat3 rotation;
    Vec4 pos;
    Vec4 prevPos;                   // last frame's; a fixed trail segment's far end
    Vec4 velocity;
    // A VelocityStep:
    f32 drag;
    u8 dragPadding[12];
    Vec4 acceleration;
    f32 swirlRate;                  // the turn of the velocity about swirlAxis, in radians a second
    u8 swirlRatePadding[12];
    Vec4 swirlAxis;
    s32 swirlMode;                  // 1 takes swirlAxis in swirlFrame's axes
    BaseObject* swirlFrame;
    Vec4 spin;
    f32 spinDrag;
    Oscillator* oscillator;         // moves it with what it lies on (a ripple's liquid)
    ObjectCallback* endCallbacks;   // called with OBJECT_NOTIFY_EFFECT_ENDED
    u8 reserved2[4];
    // The kinds' own fields.
    union {
        Vec4 cameraPoint;           // a collect flight's point on the screen
        Vec4 turnAxis;              // a key flight's
        struct {
            union {
                f32 radius;         // debris
                f32 tailTime;       // a spark: how far back along its velocity it reaches, in seconds
                s32 outlinePhase;   // a dashed outline's DashedOutlinePhase
                s32 anchor;         // a trail segment's TrailAnchor
                s32 bounces;        // a shard: clear, it ends where it hits
                PlacedObject* host; // a flash emitter, a hit mark, a glint: the object whose frame it is in
                BaseObject* hitMarkObject; // a splatter: what the stain it leaves shows
                TriggeredEffect* trailEffect; // a trail emitter: the effect it triggers
            };
            union {
                f32 bounce;         // debris: the share of its speed kept
                f32 phase;          // a dashed outline: how far the dashes have run, 0 to 1 for one spacing
                f32 trailRate;      // a trail emitter: how often it triggers the effect, a second
                s32 flashesLeft;    // a flash emitter
                s32 facesCamera;    // a splatter: drawn with its up toward the camera
                s32 strikes;        // a shard: attacks what it hits
                Effect* anchorEffect; // a trail segment
            };
            union {
                f32 friction;       // debris
                f32 trailRemainder; // a trail emitter: the fraction of a trigger carried over
                s32 dashCount;      // a dashed outline, -1 until it is first drawn
                PlacedObject* anchorObject; // a trail segment
            };
            s32 startPointId;       // a dashed outline: the point its dashes are laid from
        };
    };
    union {
        const CollectFlightParams* params; // a collect flight
        s32 (*points)(void* source, s32 max, void* out); // a dashed outline: writes the outline's points
        f32 turnAngle;              // a key flight: the turn over its life
    };
    BaseObject* source;             // what a collect flight comes from, what a dashed outline is around, or what a
                                    // key flight starts at and replaces
};

// A point of a convex hull on the screen (ComputeProjectedHull).
struct HullPoint {
    Vec4 world;
    Vec4 screen;                    // x and y projected, z the depth
    f32 angle;                      // around the lowest point
};

typedef char check_CollectFlightParams[sizeof(CollectFlightParams) == 0x70 && __alignof__(CollectFlightParams) == 16 ? 1 : -1];
typedef char check_Effect[sizeof(Effect) == 0x140 ? 1 : -1];

#endif
