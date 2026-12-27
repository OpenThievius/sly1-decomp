// SPDX-License-Identifier: CC0-1.0
// The credits over the opening scene (OpeningCredits: opening_credits.cpp).
#ifndef OPENING_CREDITS_H
#define OPENING_CREDITS_H

#include "screen_element.h"

// The lines of credits on screen at most (OpeningCredits::lineCaptions).
#define OPENING_CREDITS_LINE_COUNT 4

// The credits over the opening scene in Paris ("Sony Computer Entertainment America Presents" ...
// "And Introducing Carmelita Montoya Fox") and the caption of the place and time that ends it
// ("Paris, France, 4:20 am"): lines the scene's animation posts one by one (ANIM_EVENT_SHOW_CREDITS,
// ANIM_EVENT_POST_CREDIT_LINE), stacked downward, each a caption that fades in and out on the
// animation's clock (opening_credits.cpp).
struct OpeningCredits : ScreenElement {
    s32 lineCount;              // how many of lineCaptions are in use
    FramedCaption lineCaptions[OPENING_CREDITS_LINE_COUNT];
};

#endif
