// SPDX-License-Identifier: CC0-1.0
// Class 0x88 (descriptor g_stateGraphClass, 0x54 bytes), a direct child of the root class 0x01 and
// no class under it: a graph of states (docs/DISC.md). Written for this project from what
// the game's code does. Its own methods are its load method
// (LoadStateGraph) and its start method (StartStateGraph).
#ifndef STATE_GRAPH_H
#define STATE_GRAPH_H

#include "base_object.h"

// An entry of the graph's state table: its key (the script's name for it, FindStateEntryIndex looks
// one up) and the state a walker that arrives here as its target heads for next.
struct StateEntry {
    s32 key;
    s32 nextTarget;         // a state index (a key in the stream, LoadStateGraph), -1 none: the walker stops (StartNextStateWalkerEdge)
};

struct Animation;

// An edge of the graph (0x14 bytes): the animation that plays along it (0 for a jump taken at
// once), its two states (walked forwards, and backwards too when STATE_EDGE_FLAG_TWO_WAY is set),
// its flags (state_walker.cpp) and its weight in the random choice among edges on equally short
// ways (StartNextStateWalkerEdge).
struct StateEdge {
    Animation* anim;        // its id picks the object the first walker drives (SpawnInitialStateWalker)
    s32 from;               // the state index its animation starts at
    s32 to;                 // the state index its animation ends at
    u32 flags;
    f32 weight;
};

struct StateGraph : BaseObject {
    s32 stateCount;         // the entries at 0x38
    StateEntry* states;     // the state table
    s32 edgeCount;
    StateEdge* edges;
    s32 armed;              // set, StartStateGraph makes the graph's first walker itself (SpawnInitialStateWalker); otherwise its user makes it (CreateStateWalker)
    ObjectList walkers;     // its walkers (StateWalker::next, CreateStateWalker)
};

typedef char check_StateGraph[sizeof(StateGraph) == 0x54 ? 1 : -1];

#endif
