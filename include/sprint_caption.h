// SPDX-License-Identifier: CC0-1.0
// The caption of the Master Thief Sprints and of the bonus commentary (SprintCaption: sprint_commentary.cpp).
#ifndef SPRINT_CAPTION_H
#define SPRINT_CAPTION_H

#include "screen_element.h"

struct SprintHourglass; // pickup.h

// The states of g_sprintCaption (SprintCaption::state), the Master Thief Sprint's caption.
enum SprintCaptionState {
    SPRINT_CAPTION_STATE_OFF = 0,
    SPRINT_CAPTION_STATE_AVAILABLE = 1,     // at the level's start when its entry passes IsSprintUnlocked:
                                            // the sprint can be started
    SPRINT_CAPTION_STATE_RUNNING = 2,       // the sprint's hourglass was collected (SetSprintHourglassState):
                                            // the timer counts down
    SPRINT_CAPTION_STATE_FINISHED = 3,      // the timer stopped or a finishing exit was reached
                                            // (TakeLevelExit): the result page opens
    SPRINT_CAPTION_STATE_LEFT_LEVEL = 4,    // the level was left another way while the state was 2 or more
                                            // (TakeLevelExit)
};

// The caption above the timer (g_sprintCaption): the bonus commentary's
// prompt and credits as a level starts, and during the Master Thief Sprint its start message or
// the best time (sprint_commentary.cpp).
struct SprintCaption : ScreenElement {
    s32 state;                  // a SprintCaptionState (SetSprintCaptionState)
    f32 stateSince;             // the clock when `state` was set; unused
    s32 active;                 // state != 0
    s32 commentaryPrompt;       // 1 while "Press L for Bonus Commentary" is up: L1 then starts the commentary
                                // (UpdateSprintCaption)
    SprintHourglass* hourglass; // the sprint's hourglass pickup once it starts (StartSprintHourglass);
                                // cleared by InitSprintCaption; unused
};

#endif
