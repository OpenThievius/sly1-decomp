// SPDX-License-Identifier: CC0-1.0
// The hideout's episode choice (Hideout, class CLASS_HIDEOUT), a placed object of the hideout's
// level. Its choices are Bentley's movie selector and the five episodes; state walkers move the
// camera, Bentley and Murray between the choices' states (g_hideoutChoiceKeys). The hideout caption
// (HideoutCaption) runs it from the pad, and opens the movie selector (MovieSelector).
#ifndef HIDEOUT_H
#define HIDEOUT_H

#include "placed_object.h"
#include "screen_element.h"

struct StateGraph;       // state_graph.h
struct StateWalker;      // state_walker.h
struct StepSequence;     // step_sequence.h

// A state graph of the hideout and the walker SetupHideoutChoices makes on it.
struct HideoutWalker {
    StateGraph* graph;
    StateWalker* walker;
};

// Bentley's step sequences in the hideout: the first still to play whose condition holds plays.
enum HideoutSequence {
    HIDEOUT_SEQUENCE_WELCOME = 0,           // the first visit
    HIDEOUT_SEQUENCE_STORY_FINISHED = 1,    // once every level's key is found (LEVEL_FLAG_KEY)
    HIDEOUT_SEQUENCE_VAULTS_OPENED = 2,     // once every vault is opened (LEVEL_FLAG_VAULT)
    HIDEOUT_SEQUENCE_SPRINTS_BEATEN = 3,    // once every sprint is beaten (LEVEL_FLAG_SPRINT)
    HIDEOUT_SEQUENCE_COUNT
};

#define HIDEOUT_EPISODE_COUNT 5     // the episodes it offers, 1 to 5
#define HIDEOUT_CHOICE_COUNT 6      // and the movies before them

struct Hideout : PlacedObject {
    s32 choice;             // the current choice, -1 until the first is set (SetHideoutChoice)
    s32 keyIndex;           // the state of the choice the camera goes to: CHOICE_KEY_BROWSE, CHOICE_KEY_CONFIRMED
    f32 choiceTime;         // when the choice was set
    HideoutWalker camera;   // moves the camera shot and its target from choice to choice
    HideoutWalker bentley;  // brings Bentley in; stays in its first state
    HideoutWalker murrayPlace; // places Murray at murrayChoice
    HideoutWalker murray;   // Murray's animations there: idle, and his act once his choice is confirmed
    s32 lastChoice;         // the last choice the cursor reaches
    s32 murrayChoice;       // the choice Murray stands at: a locked episode's, or Bentley's
    u8 reserved[4];
    StepSequence* pendingSequence; // the sequence to play first (HandleHideoutCaptionInput)
    u8 sequenceReserved[4];
    BaseObject* episodePanels[HIDEOUT_EPISODE_COUNT]; // the panel of each episode 1 to 5, in the world once
                                                      // it has been entered
    Animation* episodeStartAnimations[HIDEOUT_CHOICE_COUNT]; // by choice (none for the movies), played when
                                                             // the episode starts
    StepSequence* sequences[HIDEOUT_SEQUENCE_COUNT]; // by HideoutSequence
};

typedef char check_Hideout[sizeof(Hideout) == 0x350 ? 1 : -1];

// The hideout's caption (g_hideoutCaptionText), which runs the hideout's episode choice from the pad.
struct HideoutCaption : ScreenElement {
    Hideout* hideout;           // the hideout whose choice it runs (StartHideout), null outside the hideout
    s32 voicePlaying;           // 1 while an episode's voice line plays
    f32 lastLineTime;           // when the last episode line started; -g_hideoutEpisodeLineGap at first, so
                                // that a line may play at once
};

// Bentley's movie selector in the hideout (g_movieSelector): a 4x4 grid of the sixteen movies (movie.h).
struct MovieSelector : ScreenElement {
    s32 cursor;                 // the movie under the cursor; opening puts it on the last unlocked one
};

#endif
