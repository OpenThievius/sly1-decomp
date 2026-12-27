// SPDX-License-Identifier: CC0-1.0
// The part of a hit's clip during which a press can cut the clip short: two markers of the clip begin and end it.
#ifndef PRESS_WINDOW_H
#define PRESS_WINDOW_H

#include "common.h"
#include "animation.h"
#include "level_data_ids.h"
#include "object_message.h"
#include "state_walker.h"

// Opens or closes the window by a marker that the walker's clip has passed.
inline void TrackPressWindow(s32* pressArmed, StateWalker* walker, ObjectNotice* notice)
{
    AnimationPlayer* player = notice->player;
    if (walker && player == walker->animationPlayer) {
        switch (notice->code) {
        case ANIMATION_MARKER_PRESS_ARM:
            *pressArmed = 1;
            break;
        case ANIMATION_MARKER_PRESS_DISARM:
            *pressArmed = 0;
            break;
        }
    }
}

#endif
