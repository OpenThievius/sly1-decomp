// SPDX-License-Identifier: CC0-1.0
// SignalRepeater (descriptor g_signalRepeaterClass, 0x5C0 bytes): a signal repeater, the game's
// checkpoint. When the player steps into one of its trigger shapes (CLASS_ZONE_SHAPE,
// UpdateSignalRepeater) or strikes it (HandleSignalRepeaterEvent) it activates
// (ActivateSignalRepeater): it sets its bit in the flag table and takes the table's snapshot with
// its arrival point's id (SaveFlagTableSnapshot), which a death restores (RestoreFlagTableSnapshot)
// and whose arrival point the player is put back at (StartScreenFadeFromFlagTable,
// FindArrivalPoint); it lowers the level's assist for the progress (LowerAssistForProgress, by its
// ordinal), plays its animations (CLASS_ANIMATION) and sends its state walker to activated or
// activated again. These are Bentley's signal repeaters, the checkpoints the manual names, which
// snap Sly's picture when he passes: 43 of the 51 the levels place hold a screen flash
// (ScreenFlash, screen_flash.h) that their activation animation sets off, a 0.14 s near-white
// flash. No string of the game names the class.
#ifndef SIGNAL_REPEATER_H
#define SIGNAL_REPEATER_H

#include "collider.h"

struct StateGraph;      // state_graph.h
struct BufferedStream;

struct StateWalker;     // a handle CreateStateWalker makes (state_walker.h)

// The animations a signal repeater holds (animationIds, animations), and its trigger shapes
// (triggerIds, triggers).
#define SIGNAL_REPEATER_ANIMATION_CAPACITY 4
#define SIGNAL_REPEATER_TRIGGER_CAPACITY 4

struct SignalRepeater : Collider {
    s32 animationIdCount;   // the ids at animationIds (ResolveSignalRepeaterIds looks each up)
    s32 animationIds[SIGNAL_REPEATER_ANIMATION_CAPACITY]; // AddSignalRepeaterAnimationId adds them (a level-data property)
    s32 animationCount;     // the animations found (kind 0x83), its children's and by id
    BaseObject* animations[SIGNAL_REPEATER_ANIMATION_CAPACITY]; // started once each activation (ActivateSignalRepeater)
    s32 triggerIdCount;     // the ids at triggerIds
    s32 triggerIds[SIGNAL_REPEATER_TRIGGER_CAPACITY]; // AddSignalRepeaterTriggerId adds them (a level-data property)
    s32 triggerCount;       // the trigger shapes found (kind 0x7B)
    BaseObject* triggers[SIGNAL_REPEATER_TRIGGER_CAPACITY]; // the shapes the player activates it by entering (TestPointAgainstObjectShape)
    s32 arrivalId;          // the id of its arrival point (-1 until found; SetSignalRepeaterArrivalId)
    BaseObject* arrivalPoint; // that object (CLASS_ARRIVAL_POINT; by id, else its last child of the kind), where the
                            //        player comes back after a death once it is active (SaveFlagTableSnapshot)
    StateGraph* stateGraph; // the object of id 0x545 (the loader's table g_signalRepeaterLinks)
    StateWalker* walker;    // the walker CreateStateWalker makes on stateGraph (SIGNAL_REPEATER_STATE_*)
    s32 flagIndex;          // its bit in the flag table g_flagTable (TakeFlagTableIndex)
    s32 ordinal;            // World::signalRepeaterCount when it was made: its progress mark (LowerAssistForProgress)
    u8 reserved[8];
};

typedef char check_SignalRepeater[sizeof(SignalRepeater) == 0x5C0 ? 1 : -1];

#endif
