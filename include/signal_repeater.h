// SPDX-License-Identifier: CC0-1.0
// Class 0x38 (descriptor g_signalRepeaterClass, 0x5C0 bytes): a signal repeater, the game's
// checkpoint. When the player steps into one of its trigger shapes (class 0x7B, UpdateSignalRepeater)
// or strikes it (HandleSignalRepeaterEvent) it activates (ActivateSignalRepeater): it sets its bit
// in the flag table and takes the table's snapshot with its arrival point's id
// (SaveFlagTableSnapshot), which a death restores (RestoreFlagTableSnapshot) and whose arrival
// point the player is put back at (StartScreenFadeFromFlagTable, FindArrivalPoint); it lowers the
// level's assist for the progress (LowerAssistForProgress, by its ordinal), plays its animations
// (class 0x83) and sends its state walker to activated or activated again. These are Bentley's
// signal repeaters, the checkpoints the manual names, which snap Sly's picture when he passes: 43
// of the 51 the levels place hold a screen flash (class 0x91, screen_flash.h) that their
// activation animation sets off, a 0.14 s near-white flash. No string of the game names the class.
// Written for this project from what the game's code does.
#ifndef SIGNAL_REPEATER_H
#define SIGNAL_REPEATER_H

#include "collider.h"

struct StateGraph;      // state_graph.h
struct BufferedStream;

struct StateWalker;     // a handle CreateStateWalker makes (state_walker.h)

struct SignalRepeater : Collider {
    s32 animationIdCount;   // the ids at animationIds (ResolveSignalRepeaterIds looks each up)
    s32 animationIds[4];    // AddSignalRepeaterAnimationId adds them (a level-data property)
    s32 animationCount;     // the animations found (kind 0x83), its children's and by id
    BaseObject* animations[4]; // started once each activation (ActivateSignalRepeater)
    s32 triggerIdCount;     // the ids at triggerIds
    s32 triggerIds[4];      // AddSignalRepeaterTriggerId adds them (a level-data property)
    s32 triggerCount;       // the trigger shapes found (kind 0x7B)
    BaseObject* triggers[4]; // the shapes the player activates it by entering (TestPointAgainstObjectShape)
    s32 arrivalId;          // the id of its arrival point (-1 until found; SetSignalRepeaterArrivalId)
    BaseObject* arrivalPoint; // that object (class 0x74; by id, else its last child of the kind), where the
                            //        player comes back after a death once it is active (SaveFlagTableSnapshot)
    StateGraph* stateGraph; // the object of id 0x545 (the loader's table g_signalRepeaterLinks)
    StateWalker* walker;    // the walker CreateStateWalker makes on stateGraph (SignalRepeaterStateKey)
    s32 flagIndex;          // its bit in the flag table g_flagTable (TakeFlagTableIndex)
    s32 ordinal;            // the world's count at +0x2304 when it was made: its progress mark (LowerAssistForProgress)
    u8 reserved[8];
};

typedef char check_SignalRepeater[sizeof(SignalRepeater) == 0x5C0 ? 1 : -1];

#endif
