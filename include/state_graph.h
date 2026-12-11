// SPDX-License-Identifier: CC0-1.0
// Class 0x88 (descriptor g_stateGraphClass, 0x54 bytes), a direct child of the root class 0x01 and
// no class under it: a graph of states (docs/DISC.md). Written for this project from what
// retail's code does (matching/config/us/classes.tsv). Its own methods are LoadStateGraph (slot 10,
// LoadStateGraph) and StartStateGraph (slot 16).
#ifndef STATE_GRAPH_H
#define STATE_GRAPH_H

#include "base_object.h"

// An entry of the graph's state table: its key (the script's name for it, FindStateEntryIndex looks
// one up) and the state a walker that arrives here as its target heads for next.
struct StateEntry {
    s32 key;                // 0x00
    s32 nextTarget;         // 0x04: a state index (a key in the stream, LoadStateGraph), -1 none: the walker stops (StartNextStateWalkerEdge)
};

struct Animation;

// An edge of the graph (0x14 bytes): the animation that plays along it (0 for a jump taken at
// once), its two states (walked forwards, and backwards too when STATE_EDGE_FLAG_TWO_WAY is set),
// its flags (state_walker.cpp) and its weight in the random choice among edges on equally short
// ways (StartNextStateWalkerEdge).
struct StateEdge {
    Animation* anim;        // 0x00: its id picks the object the first walker drives (SpawnInitialStateWalker)
    s32 from;               // 0x04: the state index its animation starts at
    s32 to;                 // 0x08: the state index its animation ends at
    u32 flags;              // 0x0C
    f32 weight;             // 0x10
};

struct StateGraph : BaseObject {
    s32 stateCount;         // 0x34: the entries at 0x38
    StateEntry* states;     // 0x38: the state table
    s32 edgeCount;          // 0x3C
    StateEdge* edges;       // 0x40
    s32 armed;              // 0x44: set, StartStateGraph makes the graph's first walker itself (SpawnInitialStateWalker); otherwise its user makes it (CreateStateWalker)
    ObjectList walkers;     // 0x48: its walkers (StateWalker::next, CreateStateWalker)
};

typedef char check_StateGraph[sizeof(StateGraph) == 0x54 ? 1 : -1];

void StartStateGraph(StateGraph* self);                  // slot 16

#endif
