// SPDX-License-Identifier: CC0-1.0
// Class 0x5E (ChainLink) (descriptor g_chainLinkClass, 0x340 bytes), a placed object that is one link of
// a chain: each link's first child of the same class is the next link down. The head (a link whose
// parent is not one) counts the chain when it starts, keeps one step per link (StartChainLink) and
// moves the links each frame with gravity, drag and a bend limit (SimulateChain): the player's two
// chains (Player::tailChain, secondChain) are of this class. The levels hang chains under Sly (his
// tail), under the van (its raccoon tail) and under the fire slugs (their bodies), the three things
// the developers say run the code of Sly's tail.
// Written for this project
// from what the game's code does.
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its offset.
#ifndef CHAIN_LINK_H
#define CHAIN_LINK_H

#include "placed_object.h"

#include "shapes.h"   // Quad16

// One link's step of the chain StartChainLink builds (and one more for the tip): where the link is,
// how it moves, which way it points at rest, its length and its object.
struct ChainStep {
    Vec4 pos;               // 0x00: the link's world position (its object's worldPos at start)
    Vec4 vel;               // 0x10: its velocity (ComputeObjectMotionInFrame; SimulateChain integrates it)
    Vec4 restOffset;        // 0x20: the next link's position in this link's frame (the head's tipOffset for
                            //       the last): SimulateChain turns the link so that it points along its segment
    f32 length;             // 0x30: the length of the segment from the link above (its offset's length)
    PlacedObject* node;     // 0x34: the link's object
    u8 pad38[8];
};

struct ChainLink : PlacedObject {
    ChainLink* head;        // 0x2D0: the chain's head (StartChainLink sets it in every link)
    s32 stepCount;          // 0x2D4: the links of the chain, then one more for the tip (StartChainLink); 0 when dropped
    ChainStep* steps;       // 0x2D8: stepCount records, one per link and the tip
    s32 resync;             // 0x2DC: set when the head is moved (CopyChainLinkFrame) or its fixed link is attached:
                            //        SimulateChain then takes the steps' positions back from the links
    f32 bendStiffness;      // 0x2E0: SimulateChain turns a bent step back by it times the angle
    f32 drag;               // 0x2E4: SimulateChain takes -drag * h (at most 1) of the velocity off
    f32 relDrag;            // 0x2E8: the same for the velocity relative to the step before
    f32 maxBend;            // 0x2EC: the angle a step may bend from the one before
    s32 iterations;         // 0x2F0: the substeps SimulateChain divides the frame into
    u8 pad2F4[0x300 - 0x2F4];
    Vec4 gravity;           // 0x300: added to every free step's velocity each frame
    s32 headSwings;         // 0x310: nonzero, the head's own segment swings too (steps from 1; its rest direction is the
                            //        head's rotation in its parent's frame) and a chain of one link is kept; zero, the
                            //        first segment follows the head (steps from 2) [inference]
    u8 pad314[0x320 - 0x314];
    Vec4 tipOffset;         // 0x320: where the last link's segment ends, in its frame (InitChainLink: g_chainLinkDefaultTipOffset, 100 along x)
    s32 frameStamp;         // 0x330: the frame count of the last update (SimulateChain)
    u8 pad334[0x340 - 0x334];
};

typedef char check_ChainLink[sizeof(ChainLink) == 0x340 ? 1 : -1];

#endif
