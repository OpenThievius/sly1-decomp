// SPDX-License-Identifier: CC0-1.0
// A state walker moves one object through a state graph (state_graph.h). Given a target state
// (SetStateWalkerTarget, by key) it walks there over the graph's edges by the fewest steps, picking
// at random by weight among equal ones, and each edge's animation plays on the object. The graph's script hears of
// every change of state (SCRIPT_EVENT_STATE_CHANGED), the object and the listeners each time it starts an edge or finds
// none to start (OBJECT_NOTIFY_WALKER_EDGE_STARTED). On arriving at its target it goes on to the state's
// nextTarget, if any. The bosses' phases, the minigames' stages, vaults, alarms, turrets and hover
// blasters run this way; the guards have a state machine of their own (AgentState).
#ifndef STATE_WALKER_H
#define STATE_WALKER_H

#include "common.h"

struct StateGraph;
struct StateEdge;
struct AnimationPlayer;
struct BaseObject;      // base_object.h
struct ObjectCallback;  // base_object.h
struct ClassHead;       // base_object.h

struct StateWalker {
    const ClassHead* desc;  // g_stateWalkerClass: a class head alone, so that IsObjectOfKind works on a walker
    u8 reserved[4];
    StateWalker* next;      // in the graph's list
    StateWalker* prev;
    StateWalker* worldNext; // in World::stateWalkers
    StateWalker* worldPrev;
    StateGraph* graph;      // the graph it walks
    BaseObject* object;     // the object it drives, or null
    s32 playFlags;          // the play mode flags each edge's animation is started with
    AnimationPlayer* animationPlayer; // plays the current edge's animation
    s32 currentState;       // the index of the state it is in
    s32 nextState;          // the index of the state at the far end of the edge it is on, or STATE_WALKER_STATE_NONE
    s32 targetState;        // the index of the state it heads for, or STATE_WALKER_STATE_NONE
    StateEdge* edge;        // the edge it is on
    f32 speed;              // the speed its animations play at; 1 at set-up
    ObjectCallback* listeners; // told as it starts an edge or finds none to start (CallStateWalkerListeners)
};

typedef char check_StateWalker[sizeof(StateWalker) == 0x40 ? 1 : -1];

// The key that names no state: the target key of a walker heading nowhere, and the start key of one that begins in
// the graph's first state.
#define STATE_WALKER_KEY_NONE (-1)
// The index of no state (nextState, targetState).
#define STATE_WALKER_STATE_NONE (-1)

#include "functions/state_walker.h"

// Sets *out to the key of the state the walker heads for, or of the one it is in when it heads for none.
static inline void GetStateWalkerDestinationKey(StateWalker* walker, s32* out)
{
    GetStateWalkerTargetKey(walker, out);
    if (*out == STATE_WALKER_KEY_NONE) {
        GetStateWalkerCurrentKey(walker, out);
    }
}

// Destroys the walker in *walker, if there is one, and clears it.
static inline void DestroyAndClearStateWalker(StateWalker** walker)
{
    if (*walker) {
        DestroyStateWalker(*walker);
        *walker = NULL;
    }
}

// Has the walker head for the state with a key as its object's own state changes, or puts it there at once when the
// object had no state yet (previousState -1).
static inline void SendStateWalker(StateWalker* walker, s32 key, s32 previousState)
{
    if (previousState == -1) {
        TeleportStateWalker(walker, key);
    } else {
        SetStateWalkerTarget(walker, key);
    }
}

#endif
