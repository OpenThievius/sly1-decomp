// SPDX-License-Identifier: CC0-1.0
// What is left of PAL's views of the screen element family (screen_element.h), for the PAL
// definitions of src/eu/game/screen_element/ and item_column/ that still read them. The types of
// screen_element.h lay out PAL's elements under VERSION_EU themselves (16-bit text and a line
// record, so every field from `color` on sits 0x310 later than in US, and a derived element's own
// fields start at 0x570); these views go as those files move into their shared files
// (matching/docs/VERSIONS.md). Written for this project from what PAL's code does.
#ifndef PAL_SCREEN_ELEMENT_H
#define PAL_SCREEN_ELEMENT_H

#include "common.h"
#include "screen_element.h"
#include "layout_builder.h"
#include "pal_text_reader.h"
#include "screen_to_gs.h"

// PAL's letterbox bar at full blend (US's 66.4). PAL's screen is screen_to_gs.h's, per version.
#define PAL_LETTERBOX_HEIGHT 54.305084f

// US PointerTextCaption: the text waiting is 16-bit (SetScreenElementWideText takes it).
struct PalPointerTextCaption : ScreenElement {
    s32 pending;                // 0x570
    u16* pendingText;           // 0x574
};

// US ButtonHintElement.
struct PalButtonHintElement : ScreenElement {
};

// US StackedCaptionGroup.
struct PalStackedCaptionGroup : ScreenElement {
    s32 count;                  // 0x570
    PalButtonHintElement items[4]; // 0x574: 0x570 bytes each
};

// US TitleElement.
struct PalTitleElement : ScreenElement {
    AnimRecord* icon;           // 0x570: the icon's record (FindAnimRecord), or 0
};

// US PromptElement, without US's third word: PAL's g_promptElement is 0x578 bytes (the next object,
// g_stackedCaptionGroup, starts 0x578 after it) and no PAL code reads past 0x574.
struct PalPromptElement : ScreenElement {
    s32 controllerConnected;                  // 0x570: US PromptElement::controllerConnected
    s32 offersResume;                         // 0x574: US PromptElement::offersResume
};

// US LetterboxElement and BeatGlyphElement: the base alone (0x570 bytes, the size of their PAL
// objects g_letterboxElement, g_mzRubyCallGlyphElement and g_mzRubyResponseGlyphElement).
struct PalLetterboxElement : ScreenElement {
};

struct PalBeatGlyphElement : ScreenElement {
};

#endif
