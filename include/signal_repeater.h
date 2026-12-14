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
    s32 animationIdCount;   // 0x550: the ids at animationIds (ResolveSignalRepeaterIds looks each up)
    s32 animationIds[4];    // 0x554: AddSignalRepeaterAnimationId adds them (a level-data property)
    s32 animationCount;     // 0x564: the animations found (kind 0x83), its children's and by id
    BaseObject* animations[4]; // 0x568: started once each activation (ActivateSignalRepeater)
    s32 triggerIdCount;     // 0x578: the ids at triggerIds
    s32 triggerIds[4];      // 0x57C: AddSignalRepeaterTriggerId adds them (a level-data property)
    s32 triggerCount;       // 0x58C: the trigger shapes found (kind 0x7B)
    BaseObject* triggers[4]; // 0x590: the shapes the player activates it by entering (TestPointAgainstObjectShape)
    s32 arrivalId;          // 0x5A0: the id of its arrival point (-1 until found; SetSignalRepeaterArrivalId)
    BaseObject* arrivalPoint; // 0x5A4: that object (class 0x74; by id, else its last child of the kind), where the
                            //        player comes back after a death once it is active (SaveFlagTableSnapshot)
    StateGraph* stateGraph; // 0x5A8: the object of id 0x545 (the loader's table g_signalRepeaterLinks)
    StateWalker* walker;    // 0x5AC: the walker CreateStateWalker makes on stateGraph (SignalRepeaterStateKey)
    s32 flagIndex;          // 0x5B0: its bit in the flag table g_flagTable (TakeFlagTableIndex)
    s32 ordinal;            // 0x5B4: the world's count at +0x2304 when it was made: its progress mark (LowerAssistForProgress)
    u8 pad5B8[0x5C0 - 0x5B8];
};

typedef char check_SignalRepeater[sizeof(SignalRepeater) == 0x5C0 ? 1 : -1];

void InitSignalRepeater(SignalRepeater* self);                       // init
void CopySignalRepeater(SignalRepeater* self, SignalRepeater* src);  // copy
void LoadSignalRepeater(SignalRepeater* self, BufferedStream* stream); // load
void ResolveSignalRepeaterIds(SignalRepeater* self);                 // post-load
void StartSignalRepeater(SignalRepeater* self);                      // start

#endif
