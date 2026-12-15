// SPDX-License-Identifier: CC0-1.0
// A state walker: what moves one object through a state graph (state_graph.h). CreateStateWalker
// takes it from the world's pool (World::walkerHandlePool; InitWorldPools makes 0x100 entries of
// 0x40 bytes), lists it in the world's and the graph's lists and starts it on its first edge.
// Given a target state (SetStateWalkerTarget, by key), StartNextStateWalkerEdge walks it there over
// the graph's edges by the fewest steps, picking at random by weight among equal ones; each edge's
// animation plays on the object, and every arrival is told to the script
// (SCRIPT_EVENT_STATE_CHANGED) and to its listeners. On arriving at its target it goes on to the
// state's nextTarget, if any. The bosses' phases, the minigames' stages, vaults, alarms, turrets,
// hover blasters and other objects run their own sequences this way; the guards' AgentState machine
// does not. Written for this project from what the game's code does.
#ifndef STATE_WALKER_H
#define STATE_WALKER_H

#include "common.h"

struct StateGraph;
struct StateEdge;
struct AnimationPlayer;
struct QueuedCall;
struct ClassHead;       // base_object.h

struct StateWalker {
    const ClassHead* vt;    // 0x00: g_stateWalkerMethods (CreateStateWalker), a class head of id CLASS_STATE_WALKER_METHODS
    u8 reserved[0x08 - 0x04];
    StateWalker* next;      // 0x08: in its graph's list (FindStateWalkerForObject walks it)
    StateWalker* prev;      // 0x0C: the previous one in its graph's list (the list code keeps it)
    StateWalker* worldNext; // 0x10: in World::walkerHandles (offset 0x10; FindObjectHandle walks it)
    StateWalker* worldPrev; // 0x14: the previous one in World::walkerHandles
    StateGraph* owner;      // 0x18: the graph it walks (CreateStateWalker's first argument)
    BaseObject* object;     // 0x1C: the second: the object it drives, its key in the graph's list
    s32 playFlags;          // 0x20: the play mode flags each edge's animation player is created with (CreateStateWalker's fourth argument)
    AnimationPlayer* player; // 0x24: what plays the current edge's animation (StartNextStateWalkerEdge); a
                             // message from it names it as its source (HandleTurretVanNotification)
    s32 currentState;       // 0x28: the index of the state it is in, -1 none (GetStateWalkerCurrentKey)
    s32 nextState;          // 0x2C: the index of the state at the far end of the edge it is on, -1 none (GetStateWalkerNextKey)
    s32 targetState;        // 0x30: the index of the state it heads for, -1 none (SetStateWalkerTarget, GetStateWalkerTargetKey)
    StateEdge* edge;        // 0x34: the edge it is on (StartNextStateWalkerEdge)
    f32 speed;              // 0x38: 1 at set-up; the speed along an edge
    QueuedCall* calls;      // 0x3C: told of each change (CallStateWalkerListeners), released with it
};

typedef char check_StateWalker[sizeof(StateWalker) == 0x40 ? 1 : -1];

#endif
