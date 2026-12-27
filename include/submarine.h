// SPDX-License-Identifier: CC0-1.0
// Submarine (g_submarineClass), the submarine Sly drives in Treasure in the Depths (submarine.cpp):
// the left stick moves it, the right one turns its gun and fires it.
#ifndef SUBMARINE_H
#define SUBMARINE_H

#include "controllable.h"

struct Animation;          // animation.h
struct AnimationPlayer;    // pose_source.h
struct ChestHuntManager;   // chest_hunt_manager.h
struct EffectSpawner;      // effect_spawner.h
struct PlayingSound;       // playing_sound.h
struct StateGraph;         // state_graph.h
struct StateWalker;        // state_walker.h

// The submarine's states (Submarine::state).
enum SubmarineState {
    SUBMARINE_STATE_NONE = -1,     // before the first state
    SUBMARINE_STATE_IDLE = 0,      // the left stick is released
    SUBMARINE_STATE_MOVING = 1,
    SUBMARINE_STATE_STARTING = 2,  // its start animation brings it into the arena
    SUBMARINE_STATE_EXITING = 3,   // its exit animation takes it out as the level fades
};

#define SUBMARINE_WAKE_SPAWNER_CAPACITY 3
struct Submarine : Controllable {
    s32 state;              // a SubmarineState
    s32 aimState;           // the gun's SubmarineAimState (submarine.cpp)
    f32 heading;            // where the left stick points
    f32 moveStickLength;    // how far it is pushed
    f32 aimHeading;         // where the right stick points
    f32 aimStickLength;     // how far it is pushed
    f32 topSpeed;           // the speed at a full push
    Vec4 moveVelocity;      // the velocity the left stick asks for
    StateGraph* stateGraph;
    StateWalker* stateWalker; // follows state
    PlayingSound* engineSound;
    PlacedObject* gun;      // turned toward aimHeading
    StateGraph* aimStateGraph;
    StateWalker* aimStateWalker; // follows aimState
    PlayingSound* gunSound;
    EffectSpawner* leftGunSpawner; // fires the left barrel's shots
    EffectSpawner* rightGunSpawner; // and the right barrel's
    BaseObject* wakeRoot;   // the bubbles behind it hang under it
    s32 wakeSpawnerCount;
    EffectSpawner* wakeSpawners[SUBMARINE_WAKE_SPAWNER_CAPACITY];
    ChestHuntManager* chestHunt; // the manager whose hunt it plays; without one it leaves the level at start
    Animation* exitAnimation;
    Animation* startAnimation;
    AnimationPlayer* stateAnimPlayer; // the player of either
    s32 stateAnimDone;      // set when it ends
};

typedef char check_Submarine[sizeof(Submarine) == 0x690 ? 1 : -1];

#endif
