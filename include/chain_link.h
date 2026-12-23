// SPDX-License-Identifier: CC0-1.0
// ChainLink: one link of a hanging chain; each link's first child of the class is the next one down.
// The head, the link whose parent is not one, counts the chain when it starts, keeps a step per link
// and moves them all each frame under gravity, drag and a bend limit (SimulateChain). Sly's tail, the
// raccoon tail of the van and the bodies of the fire slugs are chains.
#ifndef CHAIN_LINK_H
#define CHAIN_LINK_H

#include "placed_object.h"

// The motion of one link of a chain, and one more for the tip.
struct ChainStep {
    Vec4 pos;               // the link's position in the world
    Vec4 vel;
    Vec4 restOffset;        // the next link's position in this link's frame (tipOffset for the last): the link
                            // is turned to point along its segment
    f32 length;             // of the segment from the link above; the tip's is the last link's
    PlacedObject* node;     // the link
};

struct ChainLink : PlacedObject {
    ChainLink* head;        // the chain's head, in every link
    s32 stepCount;          // in the head: the links and one for the tip, 0 for a single link that does not swing
    ChainStep* steps;
    s32 resync;             // set when the chain was moved as a whole: the steps take their positions from the links
    f32 bendStiffness;      // how strongly a bent step turns back, per radian
    f32 drag;               // the share of its velocity a step loses per second
    f32 relativeDrag;       // the same for its velocity relative to the step before
    f32 maxBend;            // the angle a step may bend from the one before
    s32 iterations;         // substeps per frame
    Vec4 gravity;
    s32 headSwings;         // set, the first segment swings too, from the head's rest direction in its parent;
                            // clear, it follows the head
    Vec4 tipOffset;         // the way the last link's segment points, in its frame; 100 along x at set-up
    s32 frameStamp;         // the frame count of the last update
};

typedef char check_ChainLink[sizeof(ChainLink) == 0x340 ? 1 : -1];

#endif
