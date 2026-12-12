// SPDX-License-Identifier: CC0-1.0
// Role: an object that owns a state walker, made from a state graph its link table resolves; a StateWalkerGroup finds it by kind and drives its walker.
// Class 0x5C (descriptor g_stateWalkerObjectClass, 0x2E0 bytes), a placed object (under 0x02) whose own
// methods only set it up (LoadStateWalkerObject loads the common block and registers one table,
// g_stateWalkerObjectLoadLinks; StartStateWalkerObject does the same after loading). Written for this project from what
// retail's code does (matching/config/us/classes.tsv).
//
// It declares no field of its own yet: after the common block it is padding up to the
// descriptor's size.
#ifndef STATE_WALKER_OBJECT_H
#define STATE_WALKER_OBJECT_H

#include "placed_object.h"
struct BufferedStream;

struct StateWalkerObject : PlacedObject {
    StateGraph* stateGraph; // 0x2D0: what its state walker is made from (StartStateWalkerGroup)
    StateWalker* walker;    // 0x2D4: its state walker (StartStateWalkerGroup)
    PlacedObject* keyTarget; // 0x2D8: the object of link id 0x22D (g_stateWalkerObjectStartLinks): where the
                            //        key scene's key effects fly to and from (HandlePlayerNotification)
    u8 pad2DC[0x2E0 - 0x2DC];
};

typedef char check_StateWalkerObject[sizeof(StateWalkerObject) == 0x2E0 ? 1 : -1];

void LoadStateWalkerObject(StateWalkerObject* self, BufferedStream* stream);  // 0x5C slot 10 (load)
void StartStateWalkerObject(StateWalkerObject* self);                         // 0x5C slot 16 (after loading)

#endif
