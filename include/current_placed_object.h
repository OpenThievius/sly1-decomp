// SPDX-License-Identifier: CC0-1.0
// Class 0x69 (descriptor g_currentPlacedObjectClass, 0x350 bytes), a placed object (class 0x02) that makes
// itself the current one (g_currentPlacedObject) after loading. Written for this project from what
// retail's code does (matching/config/us/classes.tsv).
//
// Fields follow the parent's 0x2D0 bytes and end at the descriptor's size; they are named for
// what the code does with them; step 6 of the roadmap may rename them.
#ifndef CURRENT_PLACED_OBJECT_H
#define CURRENT_PLACED_OBJECT_H

#include "placed_object.h"

struct StateTrigger;     // state_trigger.h
struct StateWalker;      // state_walker.h

// A state graph of the choice screen and the walker SetupCurrentObjectChoices makes on it
// (CreateStateWalker): the walker moves to a choice's key (g_choiceKeys).
struct ChoiceWalker {
    StateTrigger* graph;    // 0x00
    StateWalker* walker;    // 0x04
};

// An object SetupCurrentObjectChoices can offer as the pending choice: one whose flag word (through
// 0x304) is clear; HandleSelectionCaptionInput chooses its state (ChooseStepSequenceState).
struct ChoiceSequence {
    u8 pad[0x304];
    s32* flagp;             // 0x304
};

// 0x69: after loading (slot 16) it sets two bits of the parent's doubleword at 0x2C8, sets
// 0x2D0 to -1 and has its level call SetupCurrentObjectChoices on it (AppendQueuedCall). It is the level
// choice screen: SetCurrentObjectChoice sets the choice, MoveCurrentObjectChoice moves it, ConfirmCurrentObjectChoice
// confirms it, HandleSelectionCaptionInput runs it from the pad.
struct CurrentPlacedObject : PlacedObject {
    s32 choice;             // 0x2D0: the current choice (-1 after loading; SetCurrentObjectChoice)
    s32 keyIndex;           // 0x2D4: which key of the choice the walker goes to (1 once confirmed)
    f32 choiceTime;         // 0x2D8: the clock when the choice was set
    ChoiceWalker walkers[4]; // 0x2DC: walker 0 shows the choice, 3 the confirmed one
    s32 lastChoice;         // 0x2FC: the last choice open (SetupCurrentObjectChoices counts down from 5)
    s32 walkerChoice;       // 0x300: the choice walkers 2 and 3 stand at
    u8 pad304[0x308 - 0x304];
    ChoiceSequence* pendingSequence; // 0x308: chosen at set-up, run once by HandleSelectionCaptionInput
    u8 pad30C[0x310 - 0x30C];
    StateTrigger* levelObjects[5]; // 0x310: slot 2 of each open level's is called (SetupCurrentObjectChoices)
    Animation* choiceAnimations[6]; // 0x324: by choice, played when it is confirmed (ConfirmCurrentObjectChoice)
    ChoiceSequence* sequences[4]; // 0x33C: the candidates for pendingSequence
    u8 pad34C[0x350 - 0x34C];
};

typedef char check_CurrentPlacedObject[sizeof(CurrentPlacedObject) == 0x350 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void BecomeCurrentObject(CurrentPlacedObject* self);                       // 0x69 slot 16

#endif
