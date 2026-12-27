// SPDX-License-Identifier: CC0-1.0
// Clockwerk in the air, the first two parts of the last fight (ClockwerkBoss), and the jetpack Sly fights
// him with (Jetpack). The level's script moves Clockwerk and picks what he does (ClockwerkBossMode) and
// which of his parts a rocket can hurt: the one Carmelita's shot has stunned.
#ifndef CLOCKWERK_BOSS_H
#define CLOCKWERK_BOSS_H

#include "collider.h"
#include "controllable.h"
#include "blend_item_slot.h"

struct Animation;       // animation.h
struct AnimationPlayer; // pose_source.h
struct BlendAnimation;  // animation.h
struct ObjectPool;      // object_pool.h
struct StateGraph;      // state_graph.h
struct StateWalker;     // state_walker.h

// ClockwerkBoss::mode, set by the level's script (SetClockwerkBossMode).
enum ClockwerkBossMode {
    CLOCKWERK_BOSS_MODE_NONE = -1,      // before the first mode
    CLOCKWERK_BOSS_MODE_FLY = 0,        // the chase: he flies ahead of Sly
    CLOCKWERK_BOSS_MODE_HOVER = 1,      // the second part: he hovers and turns on Sly
    CLOCKWERK_BOSS_MODE_UNUSED = 2,
    CLOCKWERK_BOSS_MODE_DOWN = 3,       // brought down: Sly goes for his head on foot
};

// The clips of his blends, picked by the way he moves and by where Sly is.
enum ClockwerkFlightClip {
    CLOCKWERK_FLIGHT_FORWARD = 0,
    CLOCKWERK_FLIGHT_LEVEL = 1,
    CLOCKWERK_FLIGHT_BACKWARD = 2,
    CLOCKWERK_FLIGHT_REST = 3,
    CLOCKWERK_FLIGHT_CLIP_COUNT
};
enum ClockwerkHoverClip {
    CLOCKWERK_HOVER_REST = 0,
    CLOCKWERK_HOVER_FORWARD = 1,
    CLOCKWERK_HOVER_LEFT = 2,
    CLOCKWERK_HOVER_RIGHT = 3,
    CLOCKWERK_HOVER_CLIP_COUNT
};
enum ClockwerkLookClip {
    CLOCKWERK_LOOK_AHEAD = 0,
    CLOCKWERK_LOOK_UP = 1,
    CLOCKWERK_LOOK_DOWN = 2,
    CLOCKWERK_LOOK_LEFT = 3,
    CLOCKWERK_LOOK_RIGHT = 4,
    CLOCKWERK_LOOK_CLIP_COUNT
};

struct ClockwerkBoss : Collider {
    s32 mode;               // ClockwerkBossMode
    f32 modeStartTime;      // the clock when the mode was set; unused
    AnimationPlayer* modePlayer; // plays the mode's blend
    BlendItemSlot flightItems[CLOCKWERK_FLIGHT_CLIP_COUNT];
    BlendAnimation* flightBlend;
    BlendItemSlot hoverItems[CLOCKWERK_HOVER_CLIP_COUNT];
    BlendAnimation* hoverBlend;
    BlendItemSlot lookItems[CLOCKWERK_LOOK_CLIP_COUNT];
    BlendAnimation* lookBlend; // turns his head to Sly, over the mode's blend
    AnimationPlayer* lookPlayer;
    PlacedObject* weakPoint; // the part a rocket hurts, set by the level's script
    Animation* hitAnimation; // what he plays when hurt, set by the script
    AnimationPlayer* hitPlayer;
};

typedef char check_ClockwerkBoss[sizeof(ClockwerkBoss) == 0x620 ? 1 : -1];

// Jetpack::mode (SetJetpackMode).
enum JetpackMode {
    JETPACK_MODE_NONE = -1,             // before the first mode
    JETPACK_MODE_IDLE = 0,              // unused: takes no hits
    JETPACK_MODE_UNUSED = 1,
    JETPACK_MODE_FLY = 2,
    JETPACK_MODE_CHARM_HIT = 3,         // knocked down, saved by a lucky charm
    JETPACK_MODE_FALL = 4,              // hit without one: Sly falls off
};

// The clips a flying jetpack's lean is blended from (Jetpack::leanItems).
enum JetpackLeanClip {
    JETPACK_LEAN_REST = 0,
    JETPACK_LEAN_LEFT = 1,
    JETPACK_LEAN_RIGHT = 2,
    JETPACK_LEAN_UP = 3,
    JETPACK_LEAN_DOWN = 4,
    JETPACK_LEAN_CLIP_COUNT = 5
};

#define JETPACK_LAUNCHER_COUNT 2

// The jetpack Sly fights the flying Clockwerk with. The level moves a frame along behind Clockwerk;
// the stick steers the jetpack about that frame and moves its reticle about Clockwerk, and Square fires
// its two rocket launchers in turn. A hit costs a lucky charm or, without one, drops Sly.
struct Jetpack : Controllable {
    s32 mode;               // JetpackMode
    f32 modeStartTime;
    AnimationPlayer* modeAnimPlayer; // plays the mode's clip
    f32 heading;            // the way it faces in the unused modes
    Mat3 targetRot;         // the rotation it turns toward
    ObjectPool* rocketPool; // the homing rockets it fires
    StateGraph* stateGraph;
    StateWalker* stateWalker; // fires the launchers in turn (JETPACK_KEY_*)
    BaseObject* flightPathObject; // unused
    PlacedObject* aimFrame; // the object it faces, in whose frame the reticle moves
    PlacedObject* reticleCenterObject; // the object the reticle stays about
    PlacedObject* anchorFrame; // the frame it flies about
    BaseObject* flameSpawners[2]; // unused
    PlacedObject* rocketLaunchers[JETPACK_LAUNCHER_COUNT]; // left and right, turned to the reticle
    PlacedObject* slyHead;  // turned to the reticle as well
    PlacedObject* packMount; // the part of Sly the pack hangs on
    BlendItemSlot leanItems[JETPACK_LEAN_CLIP_COUNT];
    BlendAnimation* leanBlend; // the clip of JETPACK_MODE_FLY
    Animation* unusedModeAnim; // that of JETPACK_MODE_UNUSED
    Animation* charmHitAnim; // that of JETPACK_MODE_CHARM_HIT
    Animation* fallAnim;    // that of JETPACK_MODE_FALL
    s32 pulseActive;        // set while its outlines pulse red after a hit; it takes no other hit meanwhile
    f32 pulseStartTime;     // when the flash began
    f32 pulseFadeStart;     // when the hit ended, from which the flash fades; TIME_NEVER during it
    f32 recoverPressTime;   // when Cross was last pressed during a hit
    s32 pressArmed;         // set while a press of Cross ends the hit early
    PlacedObject* playerFrameObject; // Sly's body on the jetpack, from which he falls
    PlacedObject* pack;     // the model of the jetpack itself
    f32 aimX;               // the reticle's place in aimFrame, in units of its reach (g_jetpackAimMapY)
    f32 aimY;               // (g_jetpackAimMapZ)
    f32 aimRateX;           // its speed
    f32 aimRateY;
    f32 steerX;             // the jetpack's place about anchorFrame, -1 to 1 (g_jetpackAnchorSideCurve)
    f32 steerY;             // (g_jetpackAnchorVerticalCurve)
    f32 steerRateX;         // its speed
    f32 steerRateY;
    s32 fallReleasePending; // set as the fall's clip lets Sly go
};

typedef char check_Jetpack[sizeof(Jetpack) == 0x710 ? 1 : -1];

#endif
