// SPDX-License-Identifier: CC0-1.0
// Hideout (descriptor g_hideoutClass, 0x350 bytes): the hideout's episode choice, a placed
// object (PlacedObject) that records itself in the hideout caption (g_hideoutCaptionText.hideout)
// after loading. Its choices are Bentley's movie selector and the five episodes; state walkers move
// between the choices' states (g_hideoutChoiceKeys).
//
// Fields follow the parent's 0x2D0 bytes and end at the descriptor's size; they are named for
// what the code does with them; step 6 of the roadmap may rename them.
#ifndef HIDEOUT_H
#define HIDEOUT_H

#include "placed_object.h"

struct StateGraph;       // state_graph.h
struct StateWalker;      // state_walker.h
struct StepSequence;     // step_sequence.h

// A state graph of the hideout (a link of g_hideoutLinks) and the walker SetupHideoutChoices makes
// on it (CreateStateWalker): the walker moves to a choice's states (g_hideoutChoiceKeys).
struct ChoiceWalker {
    StateGraph* graph;
    StateWalker* walker;
};

// The hideout's state walkers (objects 0x4F9 to 0x4FC), its episode choices (episodes 1 to 5),
// its choices (the movies and the five episodes) and its candidate step sequences (0x33B to 0x33E).
#define HIDEOUT_WALKER_COUNT 4
#define HIDEOUT_EPISODE_CHOICE_COUNT 5
#define HIDEOUT_CHOICE_COUNT 6
#define HIDEOUT_SEQUENCE_COUNT 4

// 0x69: after loading (its start method) it sets two bits of the parent's flags, sets choice to
// -1 and has its level call SetupHideoutChoices on it (AppendQueuedCall). It is the level
// hideout's episode choice: SetHideoutChoice sets the choice, MoveHideoutChoice moves it, ConfirmHideoutChoice
// confirms it, HandleHideoutCaptionInput runs it from the pad.
//
// The walkers: walker 0 goes to the current choice's state (ShowHideoutCaptions and
// HandleHideoutCaptionInput wait for it to arrive); walker 1 is made and never moved again; walkers 2
// and 3 stand at Murray's choice (murrayChoice), and while that is an episode not yet entered,
// confirming it sends walker 3 to its confirm state (ConfirmHideoutChoice) [inference: Murray and
// what he does there].
struct Hideout : PlacedObject {
    s32 choice;             // the current choice (-1 after loading; SetHideoutChoice)
    s32 keyIndex;           // which state of the choice walker 0 goes to: CHOICE_KEY_BROWSE, CHOICE_KEY_CONFIRMED
    f32 choiceTime;         // the clock when the choice was set
    ChoiceWalker walkers[HIDEOUT_WALKER_COUNT]; // the graphs of objects 0x4F9 to 0x4FC
    s32 lastChoice;         // the last choice the cursor reaches (SetupHideoutChoices counts down from 5);
                            // in US the episode there is Murray's while it is not yet open
    s32 murrayChoice;       // the choice walkers 2 and 3 stand at; while it is an episode not yet entered its
                            // caption is "Murray" (ShowHideoutCaptions) and confirming it sends walker 3 to its
                            // confirm state
    u8 reserved[4];
    StepSequence* pendingSequence; // chosen at set-up, run once by HandleHideoutCaptionInput
    u8 sequenceReserved[4];
    BaseObject* episodeObjects[HIDEOUT_EPISODE_CHOICE_COUNT]; // objects 0x510 to 0x514, by episode 1 to 5; SetupHideoutChoices adds
                                     // each to the world (addToParent) once its episode has been entered
    Animation* episodeStartAnimations[HIDEOUT_CHOICE_COUNT]; // by choice (objects 0x50B to 0x50F for episodes 1 to 5; none for
                                          // the movies), played when an episode not yet entered is confirmed
    StepSequence* sequences[HIDEOUT_SEQUENCE_COUNT]; // step sequences 0x33B to 0x33E, the candidates for pendingSequence
};

typedef char check_Hideout[sizeof(Hideout) == 0x350 ? 1 : -1];

#endif
