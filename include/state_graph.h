// SPDX-License-Identifier: CC0-1.0
// StateGraph (g_stateGraphClass): a graph of states, with an animation along each edge, that state
// walkers (state_walker.h) play their way through (docs/DISC.md).
#ifndef STATE_GRAPH_H
#define STATE_GRAPH_H

#include "base_object.h"

// An entry of the graph's state table: its key (the script's name for it, FindGraphStateIndex looks
// one up) and the state a walker that arrives here as its target heads for next.
struct GraphState {
    s32 key;
    s32 nextTarget;         // a state index (a key in the stream, LoadStateGraph); -1 for none: the walker
                            // stops (StartNextStateWalkerEdge)
};

struct Animation;

// An edge of the graph: walked forwards, and backwards too when STATE_EDGE_FLAG_TWO_WAY is set.
struct StateEdge {
    union {
        Animation* anim;    // plays along it; null for a jump taken at once. Its subjectId names the object the
                            // first walker drives (CreateInitialStateWalker)
        s32 hasAnimation;   // whether there will be one, while the graph is read (LoadStateGraph)
    };
    s32 from;               // the state index its animation starts at
    s32 to;                 // the state index its animation ends at
    u32 flags;              // STATE_EDGE_FLAG_* (state_walker.cpp)
    f32 weight;             // in the random choice among the edges on equally short ways
};

struct StateGraph : BaseObject {
    s32 stateCount;         // the entries in states
    GraphState* states;     // the state table
    s32 edgeCount;
    StateEdge* edges;
    s32 createsWalker;      // set, StartStateGraph makes the graph's first walker itself
                            // (CreateInitialStateWalker); otherwise its user makes it (CreateStateWalker)
    ObjectList walkers;     // its walkers (StateWalker::next, CreateStateWalker)
};

typedef char check_StateGraph[sizeof(StateGraph) == 0x54 ? 1 : -1];

#endif
