// SPDX-License-Identifier: CC0-1.0
// The hover blaster Sly rides (hover_blaster.cpp).
#ifndef HOVER_BLASTER_H
#define HOVER_BLASTER_H

#include "character.h"

struct StateGraph;  // state_graph.h
struct StateWalker; // state_walker.h

enum HoverBlasterState {
    HOVER_BLASTER_STATE_NONE = -1,     // before the first state is entered
    HOVER_BLASTER_STATE_PARKED = 0,
    HOVER_BLASTER_STATE_STEERED = 1,   // Sly flies it
    HOVER_BLASTER_STATE_HIT = 2,       // hit, but a lucky charm took it, or there is no Sly to throw off
    HOVER_BLASTER_STATE_THROWN = 3,    // hit without one: Sly is thrown off
};

// The hover blaster Sly rides in A Ghastly Voyage and Rapid Fire Assault, parked in the hubs that
// lead there (hover_blaster.cpp): the left stick moves it, the right one turns it and fires. The model
// of Sly on it is an object of its own, whose torso and head it sways.
struct HoverBlaster : Character {
    s32 state;              // HoverBlasterState, -1 at set-up
    f32 stateTime;          // unused
    s32 recovering;         // a lucky charm just took a hit: it cannot be hit, and its outlines pulse red
    f32 hitTime;            // when it was last hit
    f32 hitEndTime;         // when that hit's state ended; TIME_NEVER while it lasts
    u8 reserved[4];
    s32 pressArmed;         // the right stick can cut the hit's clip short
    s32 parkable;           // it starts parked and Cross parks it, in a level where Sly walks
    BodyContact* hitContacts; // this frame's contacts with attacking parts
    PlacedObject* riderModel; // Sly as he sits on it
    PlacedObject* riderTorso;
    StoredPoseSource* riderTorsoPose; // where its springs draw the torso
    PlacedObject* riderHead;
    StoredPoseSource* riderHeadPose;
    StateGraph* walkerGraph;
    StateWalker* walker;    // follows state, and fires (HOVER_BLASTER_KEY_FIRE)
};

typedef char check_HoverBlaster[sizeof(HoverBlaster) == 0x760 ? 1 : -1];

#endif
