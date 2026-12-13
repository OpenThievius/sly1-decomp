// SPDX-License-Identifier: CC0-1.0
// Class 0x69 (descriptor g_hideoutClass, 0x350 bytes): the hideout's episode choice, a placed object
// (class 0x02) that records itself in the hideout caption (g_hideoutCaption.hideout, label
// g_hideoutCaptionHideout) after loading. Its choices are Bentley's movie selector and the five
// episodes; state walkers move between the choices' states (g_hideoutChoiceKeys). Written for this
// project from what retail's code does (matching/config/us/classes.tsv).
//
// Fields follow the parent's 0x2D0 bytes and end at the descriptor's size; they are named for
// what the code does with them; step 6 of the roadmap may rename them.
#ifndef HIDEOUT_H
#define HIDEOUT_H

#include "placed_object.h"

struct StateGraph;       // state_graph.h
struct StateWalker;      // state_walker.h

// A state graph of the hideout (a link of g_hideoutLinks) and the walker SetupHideoutChoices makes
// on it (CreateStateWalker): the walker moves to a choice's states (g_hideoutChoiceKeys).
struct ChoiceWalker {
    StateGraph* graph;      // 0x00
    StateWalker* walker;    // 0x04
};

// A step sequence as SetupHideoutChoices sees it: one not yet played (its played flag, playedSlot,
// clear) may become the pending sequence; HandleHideoutCaptionInput triggers it (TriggerStepSequence).
struct ChoiceSequence {
    u8 pad[0x304];
    s32* playedSlot;        // 0x304: StepSequence::playedSlot
};

// 0x69: after loading (its start method) it sets two bits of the parent's doubleword at 0x2C8, sets
// 0x2D0 to -1 and has its level call SetupHideoutChoices on it (AppendQueuedCall). It is the level
// hideout's episode choice: SetHideoutChoice sets the choice, MoveHideoutChoice moves it, ConfirmHideoutChoice
// confirms it, HandleHideoutCaptionInput runs it from the pad.
//
// The walkers: walker 0 goes to the current choice's state (ShowHideoutCaptions and
// HandleHideoutCaptionInput wait for it to arrive); walker 1 is made and never moved again; walkers 2
// and 3 stand at Murray's choice (murrayChoice), and while that is an episode not yet entered,
// confirming it sends walker 3 to its confirm state (ConfirmHideoutChoice) [inference: Murray and
// what he does there].
struct Hideout : PlacedObject {
    s32 choice;             // 0x2D0: the current choice (-1 after loading; SetHideoutChoice)
    s32 keyIndex;           // 0x2D4: which state of the choice walker 0 goes to: CHOICE_KEY_BROWSE, CHOICE_KEY_CONFIRMED
    f32 choiceTime;         // 0x2D8: the clock when the choice was set
    ChoiceWalker walkers[4]; // 0x2DC: the graphs of objects 0x4F9 to 0x4FC
    s32 lastChoice;         // 0x2FC: the last choice the cursor reaches (SetupHideoutChoices counts down from 5);
                            // in US the episode there is Murray's while it is not yet open
    s32 murrayChoice;       // 0x300: the choice walkers 2 and 3 stand at; while it is an episode not yet entered its
                            // caption is "Murray" (ShowHideoutCaptions) and confirming it sends walker 3 to its
                            // confirm state
    u8 pad304[0x308 - 0x304];
    ChoiceSequence* pendingSequence; // 0x308: chosen at set-up, run once by HandleHideoutCaptionInput
    u8 pad30C[0x310 - 0x30C];
    BaseObject* episodeObjects[5];   // 0x310: objects 0x510 to 0x514, by episode 1 to 5; SetupHideoutChoices adds
                                     // each to the world (addToParent) once its episode has been entered
    Animation* episodeStartAnimations[6]; // 0x324: by choice (objects 0x50B to 0x50F for episodes 1 to 5; none for
                                          // the movies), played when an episode not yet entered is confirmed
    ChoiceSequence* sequences[4]; // 0x33C: step sequences 0x33B to 0x33E, the candidates for pendingSequence
    u8 pad34C[0x350 - 0x34C];
};

typedef char check_Hideout[sizeof(Hideout) == 0x350 ? 1 : -1];

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void StartHideout(Hideout* self);                       // class 0x69's start method

#endif
