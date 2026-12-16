// SPDX-License-Identifier: CC0-1.0
// The warp page (class 0x67), its entries and cursor, and the warp menu that opens it, with the
// static initializer that builds the menu's text style and circle scales
// (ConstructWarpTextStyleGlobalsAtStartup). Its data ends with a build stamp no code reads. Its
// name is ours, after the warp menu.
#include "common.h"
#include "sound_effect_id.h"
#include "list_iter.h"
#include "list_walk.h"
#include "warp_page.h"
#include "globals.h"
#include "camera.h"
#include "object_link.h"
#include "game_clock.h"
#include "pad_record.h"
#include "screen_fade.h"
#include "transform_object.h"
#include "game_progress.h"
#include "animation.h"
#include "shapes.h"
#include "scaled_transform.h"
#include "object_finder.h"
#include "layout_builder.h"
#include "font_frame.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/colored_triangle_set.h"
#include "functions/effect_spawner.h"
#include "functions/matrix.h"
#include "functions/screen_element_set.h"
#include "functions/pad_input.h"
#include "functions/screen_element.h"
#include "element_stack.h"
#include "functions/sound_system.h"
#include "functions/font.h"
#include "functions/game_progress.h"
#include "functions/placed_object.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/screen_fade.h"
#include "functions/warp_menu.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/memory_set.h"
#include "functions/object_list.h"
#include "functions/render_frame.h"
#include "functions/sine.h"
#include "gs_registers.h"
#include "math_constants.h"
#include "screen_to_gs.h"

// The camera zoom the warp page is built at (ApplyWarpPageTransform).
#ifdef VERSION_EU
#define WARP_PAGE_ZOOM 0.975f
#else
#define WARP_PAGE_ZOOM 1.0f
#endif

// A point of the fan DrawColoredCircle draws: its color and, at 0x10, its position.
struct FanPoint { s32 k; s32 pad[3]; f32 x; f32 y; };

// The target HandleWarpMenuInput eases WarpPageList::scale to over an entry that cannot be warped to
// (1 over one that can). Nothing reads that field, so it changes nothing on screen.
f32 g_warpMenuUnavailableScale = 0.5f;
// By slot (episode), the episode flag that makes WARP_ENTRY_HUB_GATE available: a key lock sets its
// own flag on the episode when all its keys are found (player.cpp); episode 5 has none. Then the
// page's links: the open and close animations, and each entry's animation, marks and anchors.
s32 g_warpHubGateFlags[6] = { 0, 2, 4, 4, 4, 0 };
ObjectLink g_warpPageLinks[52] = {
    { OBJECT_LINK_UNREAD, 0x1CB, offsetof(WarpPage, openAnimation) },
    { OBJECT_LINK_UNREAD, 0x1CC, offsetof(WarpPage, closeAnimation) },
    { OBJECT_LINK_UNREAD, 0x1CD, offsetof(WarpPage, entries[0].animation) },
    { OBJECT_LINK_UNREAD, 0x1CE, offsetof(WarpPage, entries[1].animation) },
    { OBJECT_LINK_UNREAD, 0x1CF, offsetof(WarpPage, entries[2].animation) },
    { OBJECT_LINK_UNREAD, 0x1D0, offsetof(WarpPage, entries[3].animation) },
    { OBJECT_LINK_UNREAD, 0x1D1, offsetof(WarpPage, entries[4].animation) },
    { OBJECT_LINK_UNREAD, 0x1D2, offsetof(WarpPage, entries[5].animation) },
    { OBJECT_LINK_UNREAD, 0x1D3, offsetof(WarpPage, entries[6].animation) },
    { OBJECT_LINK_UNREAD, 0x1D4, offsetof(WarpPage, entries[7].animation) },
    { OBJECT_LINK_UNREAD, 0x1D5, offsetof(WarpPage, entries[8].animation) },
    { OBJECT_LINK_UNREAD, 0x1D6, offsetof(WarpPage, entries[10].animation) },
    { OBJECT_LINK_UNREAD, 0x1E2, offsetof(WarpPage, entries[0].cursorObject) },
    { OBJECT_LINK_UNREAD, 0x1E3, offsetof(WarpPage, entries[1].cursorObject) },
    { OBJECT_LINK_UNREAD, 0x1E4, offsetof(WarpPage, entries[2].cursorObject) },
    { OBJECT_LINK_UNREAD, 0x1E5, offsetof(WarpPage, entries[3].cursorObject) },
    { OBJECT_LINK_UNREAD, 0x1E6, offsetof(WarpPage, entries[4].cursorObject) },
    { OBJECT_LINK_UNREAD, 0x1E7, offsetof(WarpPage, entries[5].cursorObject) },
    { OBJECT_LINK_UNREAD, 0x1E8, offsetof(WarpPage, entries[6].cursorObject) },
    { OBJECT_LINK_UNREAD, 0x1E9, offsetof(WarpPage, entries[7].cursorObject) },
    { OBJECT_LINK_UNREAD, 0x1EA, offsetof(WarpPage, entries[8].cursorObject) },
    { OBJECT_LINK_UNREAD, 0x1EC, offsetof(WarpPage, entries[10].cursorObject) },
    { OBJECT_LINK_UNREAD, 0x1EB, offsetof(WarpPage, entries[9].cursorObject) },
    { OBJECT_LINK_UNREAD, 0x1D7, offsetof(WarpPage, entries[0].availableObject) },
    { OBJECT_LINK_UNREAD, 0x1D8, offsetof(WarpPage, entries[1].availableObject) },
    { OBJECT_LINK_UNREAD, 0x1D9, offsetof(WarpPage, entries[2].availableObject) },
    { OBJECT_LINK_UNREAD, 0x1DA, offsetof(WarpPage, entries[3].availableObject) },
    { OBJECT_LINK_UNREAD, 0x1DB, offsetof(WarpPage, entries[4].availableObject) },
    { OBJECT_LINK_UNREAD, 0x1DC, offsetof(WarpPage, entries[5].availableObject) },
    { OBJECT_LINK_UNREAD, 0x1DD, offsetof(WarpPage, entries[6].availableObject) },
    { OBJECT_LINK_UNREAD, 0x1DE, offsetof(WarpPage, entries[7].availableObject) },
    { OBJECT_LINK_UNREAD, 0x1DF, offsetof(WarpPage, entries[8].availableObject) },
    { OBJECT_LINK_UNREAD, 0x1E1, offsetof(WarpPage, entries[10].availableObject) },
    { OBJECT_LINK_UNREAD, 0x1E0, offsetof(WarpPage, entries[9].availableObject) },
    { OBJECT_LINK_UNREAD, 0x1F8, offsetof(WarpPage, entries[0].secondAnchor) },
    { OBJECT_LINK_UNREAD, 0x1F9, offsetof(WarpPage, entries[2].secondAnchor) },
    { OBJECT_LINK_UNREAD, 0x1FA, offsetof(WarpPage, entries[3].secondAnchor) },
    { OBJECT_LINK_UNREAD, 0x1FB, offsetof(WarpPage, entries[4].secondAnchor) },
    { OBJECT_LINK_UNREAD, 0x1FC, offsetof(WarpPage, entries[5].secondAnchor) },
    { OBJECT_LINK_UNREAD, 0x1FD, offsetof(WarpPage, entries[6].secondAnchor) },
    { OBJECT_LINK_UNREAD, 0x1FE, offsetof(WarpPage, entries[7].secondAnchor) },
    { OBJECT_LINK_UNREAD, 0x1FF, offsetof(WarpPage, entries[8].secondAnchor) },
    { OBJECT_LINK_UNREAD, 0x1ED, offsetof(WarpPage, entries[0].firstAnchor) },
    { OBJECT_LINK_UNREAD, 0x1EE, offsetof(WarpPage, entries[1].firstAnchor) },
    { OBJECT_LINK_UNREAD, 0x1EF, offsetof(WarpPage, entries[2].firstAnchor) },
    { OBJECT_LINK_UNREAD, 0x1F0, offsetof(WarpPage, entries[3].firstAnchor) },
    { OBJECT_LINK_UNREAD, 0x1F1, offsetof(WarpPage, entries[4].firstAnchor) },
    { OBJECT_LINK_UNREAD, 0x1F2, offsetof(WarpPage, entries[5].firstAnchor) },
    { OBJECT_LINK_UNREAD, 0x1F3, offsetof(WarpPage, entries[6].firstAnchor) },
    { OBJECT_LINK_UNREAD, 0x1F4, offsetof(WarpPage, entries[7].firstAnchor) },
    { OBJECT_LINK_UNREAD, 0x1F5, offsetof(WarpPage, entries[8].firstAnchor) },
    { OBJECT_LINK_UNREAD, 0x1F7, offsetof(WarpPage, entries[10].firstAnchor) },
};
s32 g_pendingWarpEntry = -1;
f32 g_warpPointRamp[4] = { 600.0f, 0.0f, 0.25f, 0.0f };
f32 g_warpRingScaleRamp[4] = { 2.0f, 0.0f, 0.100000001f, 0.0f };
f32 g_warpMarkRampFromMenu[4] = { 2.0f, 0.0f, 0.100000001f, 0.0f };
f32 g_warpMarkRamp[4] = { 1.0f, 0.0f, 0.200000003f, 0.0f };
s32 g_tideOfTerrorWarpCursors[11][4] = {
    { 1, 10, 10, 5 },
    { 2, 0, 3, 5 },
    { -1, 1, 3, 5 },
    { 2, 10, -1, 1 },
    { 8, -1, 5, 7 },
    { 2, 0, 1, 4 },
    { -1, 7, 7, 8 },
    { 6, 8, 4, 6 },
    { 6, -1, 7, -1 },
    { -1, -1, -1, -1 },
    { 0, -1, -1, 0 }
};
s32 g_sunsetSnakeEyesWarpCursors[11][4] = {
    { 4, 10, 4, 10 },
    { 8, 0, 4, 3 },
    { 5, 3, 1, -1 },
    { 2, 10, 1, -1 },
    { 7, 0, -1, 1 },
    { 8, 2, 8, -1 },
    { 8, 7, -1, 8 },
    { 6, 4, -1, 1 },
    { -1, 1, 6, 5 },
    { -1, -1, -1, -1 },
    { 3, -1, 0, -1 }
};
s32 g_viciousVoodooWarpCursors[11][4] = {
    { 1, 10, 10, 1 },
    { 3, 0, 7, 2 },
    { 4, 0, 1, -1 },
    { 8, 1, 1, 4 },
    { 3, 2, 1, 2 },
    { 6, 10, -1, 8 },
    { -1, 5, -1, 8 },
    { -1, 0, 8, 1 },
    { -1, 7, 5, 7 },
    { -1, -1, -1, -1 },
    { 5, -1, -1, 0 }
};
s32 g_fireInTheSkyWarpCursors[11][4] = {
    { 1, 10, 10, 2 },
    { 7, 0, 4, 2 },
    { 5, 0, 1, 5 },
    { 8, 4, -1, 4 },
    { 3, 10, 3, 1 },
    { 6, 2, 1, -1 },
    { -1, 5, 7, -1 },
    { 8, 1, 8, 6 },
    { -1, 4, 3, 1 },
    { -1, -1, -1, -1 },
    { 4, -1, -1, 0 }
};
s32 g_coldHeartOfHateWarpCursors[11][4] = {
    { 2, 10, 2, 4 },
    { -1, -1, -1, -1 },
    { 3, 0, -1, 3 },
    { 8, 0, 2, 4 },
    { 5, 0, 3, 5 },
    { 6, 4, 4, -1 },
    { 8, 5, 8, -1 },
    { -1, -1, -1, -1 },
    { -1, 3, -1, 6 },
    { -1, -1, -1, -1 },
    { 0, -1, -1, 0 }
};
s32 (*g_warpCursorTables[6])[4] = { NULL, (s32(*)[4])g_tideOfTerrorWarpCursors, (s32(*)[4])g_sunsetSnakeEyesWarpCursors, (s32(*)[4])g_viciousVoodooWarpCursors, (s32(*)[4])g_fireInTheSkyWarpCursors, (s32(*)[4])g_coldHeartOfHateWarpCursors };
#ifndef VERSION_EU
// PAL has no style here (its InitWarpMenu draws without one): its static initializer only
// sets g_warpInnerCircleScale.
BuiltFrameStyle g_warpTextStyle(FRAME_LINE_DOUBLE, 2, 1, 0.3f);
#endif
f32 g_warpKeyGlyphScale = 0.3f;
f32 g_warpUnusedScale1 = 0.3f;   // unread
f32 g_warpUnusedScale2 = 0.6f;   // unread
f32 g_warpCircleScale = 24.0f;
f32 g_warpInnerCircleScale = g_warpCircleScale * 0.75f;
s32 g_pendingWarpEntryReversed = 0;
char g_warpUnusedText[8] = "jojo";
// The build's date and time, and its stamp, as each version's bytes hold them.
#ifdef VERSION_EU
#define BUILD_DATE "11/21/02 21:05"
#define BUILD_STAMP "1121.2105"
#else
#define BUILD_DATE "08/24/02 22:06"
#define BUILD_STAMP "0824.2206"
#endif
char g_buildDateText[16] = BUILD_DATE;
char g_buildStampText[12] = BUILD_STAMP;

// The warp entry the player is at: the saved level's entry, or the hideout's when the game
// resumes in the hideout; the page compares its cursor with it before confirming.
s32 GetCurrentWarpEntry(void)
{
    if (g_elementStack.resumeState != ELEMENT_STACK_HIDEOUT) {
        return g_saveData->levelIndex;
    }
    return WARP_ENTRY_HIDEOUT;
}

// True when warp entry `entry` can be warped to on this page: a level entry once its level of the
// page's episode (slot) has been entered (LEVEL_FLAG_VISITED in the save), the hub gate entry once
// the hub has been entered and the episode has its g_warpHubGateFlags flag, the hideout always.
// Slot 5 (the last episode, which has no levels 1 and 7) has no entries 1 and 7. The episode and
// level looked at go to outEpisode and outLevel when given (for the hub gate entry: -1 in PAL,
// unset in US).
s32 IsWarpEntryAvailable(WarpPage* self, s32 entry, s32* outEpisode, s32* outLevel)
{
#ifdef VERSION_EU
    // PAL starts the episode and level at -1
    s32 episode = -1;
    s32 level = -1;
    s32 available = 0;
#else
    s32 available = 0;
    s32 episode;
    s32 level;
#endif
    if (entry == WARP_ENTRY_HIDEOUT) {
        episode = 0;
        level = 4;   // the hideout's level in episode 0
        available = 1;
    } else {
        s32 slot = self->slot;
        s32 allowed = 1;
        if (slot == 5 && (entry == 1 || entry == 7)) {
            allowed = 0;
        }
        if (entry == WARP_ENTRY_HUB_GATE) {
            if (allowed != 0) {
                if (g_saveData->episodes[slot].levels[WARP_ENTRY_HUB].flags & LEVEL_FLAG_VISITED) {
                    s32 episodeFlags = g_saveData->episodes[slot].flags;
                    available = (episodeFlags & g_warpHubGateFlags[slot]) != 0;
                }
            }
        } else {
            s32 isLevel = entry < WARP_ENTRY_LEVEL_COUNT;
            level = -1;
            if (isLevel) {
                level = entry;
            }
            episode = slot;
            available = 0;
            if (allowed != 0) {
                available = g_saveData->episodes[episode].levels[level].flags & LEVEL_FLAG_VISITED;
            }
        }
    }
    if (outEpisode != NULL) {
        *outEpisode = episode;
    }
    if (outLevel != NULL) {
        *outLevel = level;
    }
    return available;
}

// True when the cursor may stop on the entry (and DrawWarpMenu draws its rings): never the hub gate
// entry; an entry that is available, or a key level whose part of the hub is open even though it
// has not been entered yet: the hub opens levels 2 to 5 of episode 1 (2 to 4 of episodes 2 to 4),
// the hub gate levels 6 and 7 (5 to 7). Such a level is shown but HandleWarpMenuInput refuses it.
s32 IsWarpEntryReachable(WarpPage* page, s32 entry)
{
    s32 reachable;
    if (entry == WARP_ENTRY_HUB_GATE) {
        return 0;
    }
    reachable = IsWarpEntryAvailable(page, entry, NULL, NULL);
    if (reachable == 0) {
        switch (page->slot) {
        case 1:
            if (entry >= 2) {
                if (entry < 6) {
                    reachable = IsWarpEntryAvailable(page, WARP_ENTRY_HUB, NULL, NULL);
                } else if (entry < 8) {
                    reachable = IsWarpEntryAvailable(page, WARP_ENTRY_HUB_GATE, NULL, NULL);
                }
            }
            break;
        case 2:
        case 3:
        case 4:
            if (entry >= 2) {
                if (entry < 5) {
                    reachable = IsWarpEntryAvailable(page, WARP_ENTRY_HUB, NULL, NULL);
                } else if (entry < 8) {
                    reachable = IsWarpEntryAvailable(page, WARP_ENTRY_HUB_GATE, NULL, NULL);
                }
            }
            break;
        }
    }
    return reachable;
}

// The warp page's start method: starts the placed object, sets its flag bits 40-41 to 1, becomes
// the map screen list's current page when an episode is under way (in an episode's level), and
// takes its slot from its id in any level (0x1C7 to 1, 0x1C8 to 2, 0x1C9 to 3, 0x1C6 to 4, 0x1CA to
// 5; the hideout's five pages need these ids, as HandleHideoutCaptionInput opens nodes[choice];
// else the current episode), registering itself there.
void StartWarpPage(WarpPage* self)
{
    StartPlacedObject(self);
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
    if (g_saveData->episodeIndex) {
        WarpPageList* list = &g_mapScreenList;
        ((PtrP*)&list->current)->v = self;
    }
    switch (self->id) {
    case 0x1C7: self->slot = 1; break;
    case 0x1C8: self->slot = 2; break;
    case 0x1C9: self->slot = 3; break;
    case 0x1C6: self->slot = 4; break;
    case 0x1CA: self->slot = 5; break;
    default: self->slot = g_saveData->episodeIndex; break;
    }
    g_mapScreenList.nodes[self->slot] = self;
}

// The warp page's post-load method: resolves its links, starts its child objects, gives each
// entry a random phase (0 to 2 pi) and speed (0.5 to 0.7) for its idle spin, clears its ring scales,
// and selects no entry.
void PostLoadWarpPage(WarpPage* self)
{
    ListFrame walk;
    BaseObject* child;

    PostLoadPlacedObject(self);
    ResolveObjectLinks(self, sizeof(g_warpPageLinks) / sizeof(g_warpPageLinks[0]), g_warpPageLinks);
    BeginListWalk::Of(&walk, &self->children);
    while ((child = ListWalkNextBase::Of(&walk)) != NULL) {
        StartAndDetachObject(child);
    }
    WarpEntry* entry = self->entries;
    for (s32 i = 0; i < WARP_ENTRY_COUNT; i++) {
        entry->ringScale = entry->ringScaleTarget = 0.0f;
        entry->phase = RandomFloatInRange(0.0f, TWO_PI);
        entry->speed = RandomFloatInRange(0.5f, 0.7f);
        entry++;
    }
    self->selected = -1;
    g_activeListFrames = walk.prev;
}

// Shows the caption of the entry (its level's name; episode 0's level 4 for the hideout, none for
// the hub gate entry) and makes it the selected entry.
void SelectWarpPageEntry(WarpPage* self, s32 entry)
{
    if (entry == WARP_ENTRY_HIDEOUT) {
#ifdef VERSION_EU
        SetElementWideTextFromEntry(&g_copiedTextCaption, 0, 4);
#else
        SetElementTextFromEntry(&g_copiedTextCaption, 0, 4);
#endif
    } else {
        CopiedTextCaption* caption = &g_copiedTextCaption;
        s32 isLevel = entry < WARP_ENTRY_LEVEL_COUNT;
        s32 level = isLevel ? entry : -1;
#ifdef VERSION_EU
        SetElementWideTextFromEntry(caption, self->slot, level);
#else
        SetElementTextFromEntry(caption, self->slot, level);
#endif
    }
    SetWarpPageSelectedEntry(self, entry);
}

// Stores the warp entry whose animation has just played and whether it played in reverse, for
// AnnouncePendingWarpEntry in the level the warp loads; the first argument (the page) is unused.
void SetPendingWarpEntry(s32 unused, s32 entry, s32 reversed)
{
    g_pendingWarpEntry = entry;
    g_pendingWarpEntryReversed = reversed;
}

// When the page closes after a warp (SetWarpPageMode, CLOSING) and a warp entry is pending: shows
// the letterbox and the title caption of the level now being played, holds the entry's animation
// where the warp left it (at its start after a reverse play, at its end otherwise), gives back to
// their parents the objects the page's close animation hides, and clears the pending entry.
void AnnouncePendingWarpEntry(WarpPage* self)
{
    if (g_pendingWarpEntry == -1) return;
    // The letterbox (shorter in the hideout, level 4 of episode 0) and the level's title caption.
    SetScreenElementHoldTime(&g_letterboxElement, LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex) == LEVEL_KEY_HIDEOUT ? 0.5f : 2.0f);
    g_letterboxElement.vt->setMode(&g_letterboxElement, SCREEN_ELEMENT_MODE_SHOWN);
    CopiedTextCaption* caption = &g_copiedTextCaption;
    caption->pending = 0;
    caption->vt->setMode(caption, SCREEN_ELEMENT_MODE_HIDDEN);
#ifdef VERSION_EU
    SetElementWideTextFromEntry(caption, g_saveData->episodeIndex, g_saveData->levelIndex);
#else
    SetElementTextFromEntry(caption, g_saveData->episodeIndex, g_saveData->levelIndex);
#endif
    caption->announce = 1;
    SetScreenElementHoldTime(caption, 0.0f);
    caption->vt->setMode(caption, SCREEN_ELEMENT_MODE_SHOWN);
    // Hold the entry's animation where the warp left it (rate 0), and bring back what the close hides.
    Animation* animation = self->entries[g_pendingWarpEntry].animation;
    if (animation != NULL) {
        f32 startTime = 0.0f;
        if (g_pendingWarpEntryReversed == 0) startTime = animation->length;
        ReplaceAnimationPlayer(animation, self, 0, (AnimationPlayer**)&self->entryPlayer, startTime, 0.0f);
    }
    if (self->closeAnimation != NULL) {
        for (s32 i = 0; i < self->closeAnimation->startCount; i++) {
            AnimEvent* event = &self->closeAnimation->startList[i];
            if (event->kind == ANIM_EVENT_HIDE_OBJECT) {
                BaseObject* object = FindFirstObjectById(self->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, event->firstArg.i, self);
                if (object != NULL) object->desc->addToParent(object);
            }
        }
    }
    g_pendingWarpEntry = -1;
}

// Update slot of the warp page, every frame: by mode, CLOSED stops the page's animations and takes
// it out of the world once both are gone, BROWSING moves the highlight to the cursor's entry and
// eases the marker point towards it, WARPING plays the warp's entry animation once: the
// destination's in reverse, or, to the hub when no player chose it, the level being left's
// forwards; then every entry's ring scale, spin and mark levels ease towards their targets.
void UpdateWarpPage(WarpPage* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    switch (self->mode) {
    case WARP_PAGE_CLOSED:
        if (self->closePlayer != NULL) {
            StopAnimationPlayer(self->closePlayer);
            self->closePlayer = NULL;
        }
        if (self->entryPlayer != NULL) {
            StopAnimationPlayer(self->entryPlayer);
            self->entryPlayer = NULL;
        }
        if (self->closePlayer == NULL && self->entryPlayer == NULL) {
            self->desc->removeFromParent(self);
        }
        break;
    case WARP_PAGE_BROWSING:
        if (self->lastCursor != self->cursor) {
            SelectWarpPageEntry(self, self->cursor);
            if (IsWarpEntryAvailable(self, self->lastCursor, NULL, NULL) != 0) {
                self->entries[self->lastCursor].cursorLevel = 0.0f;
            }
            if (IsWarpEntryAvailable(self, self->cursor, NULL, NULL) != 0) {
                self->entries[self->cursor].cursorLevel = 1.0f;
            }
            self->entries[WARP_ENTRY_HUB_GATE].cursorLevel = self->entries[WARP_ENTRY_HUB].cursorLevel;
            self->lastCursor = self->cursor;
        }
        Vu0::Q(self->smoothPoint) = ApproachPointWithRamp(Vu0::Q(self->smoothPoint), Vu0::Q(self->targetPoint), g_gameClock.step,
                                                          (RampProfile*)g_warpPointRamp, NULL);
        break;
    case WARP_PAGE_WARPING:
        if (self->lastCursor != self->cursor) {
            if (self->warpChosen == 0) {
                SelectWarpPageEntry(self, self->cursor);
                SetScreenElementHoldTime(&g_copiedTextCaption, 0.0f);
                g_copiedTextCaption.vt->show(&g_copiedTextCaption);
            }
            s64 cursor = self->cursor;
            s32 reverse = 0;
            if (cursor != WARP_ENTRY_HUB || self->warpChosen != 0) {
                reverse = 1;
            }
            s32 target;
            if (reverse != 0) {
                target = self->cursor;
            } else {
                target = GetCurrentWarpEntry();
            }
            Animation* animation = self->entries[target].animation;
            if (g_elementStack.resumeState != ELEMENT_STACK_HIDEOUT) {
                self->entries[GetCurrentWarpEntry()].cursorLevel = 0.0f;
                self->entries[self->cursor].cursorLevel = 1.0f;
                self->entries[self->cursor].availableLevel = 1.0f;
                self->entries[WARP_ENTRY_HUB_GATE].cursorLevel = self->entries[WARP_ENTRY_HUB].cursorLevel;
            }
            if (animation != NULL) {
                f32 start = 0.0f;
                if (reverse != 0) {
                    start = animation->length;
                }
                f32 rate = 1.0f;
                if (reverse != 0) {
                    rate = -1.0f;
                }
                ReplaceAnimationPlayer(animation, self, ANIMATION_PLAYER_FOLLOW_CURVES, (AnimationPlayer**)&self->entryPlayer, start, rate);
                SetPendingWarpEntry((s32)self, target, reverse);
            }
            self->warpChosen = 0;
            self->lastCursor = self->cursor;
        }
        break;
    }
    if (self->mode != WARP_PAGE_CLOSED) {
        for (s32 i = 0; i < WARP_ENTRY_COUNT; i++) {
            WarpEntry* entry = &self->entries[i];
            entry->ringScale = ApproachValueWithRamp(entry->ringScale, entry->ringScaleTarget, g_gameClock.step, (RampProfile*)g_warpRingScaleRamp, NULL);
            entry->phase = WrapAngle(entry->phase + entry->speed * g_gameClock.step);
            PlacedObject* availableMark = entry->availableObject;
            PlacedObject* cursorMark = entry->cursorObject;
            if (availableMark != NULL) {
                availableMark->rampNode->level = ApproachValueWithRamp(availableMark->rampNode->level, entry->availableLevel, dt,
                                                       (RampProfile*)(self->openKind == WARP_OPEN_FROM_MENU ? g_warpMarkRampFromMenu : g_warpMarkRamp), NULL);
            }
            if (cursorMark != NULL) {
                cursorMark->rampNode->level = ApproachValueWithRamp(cursorMark->rampNode->level, entry->cursorLevel, dt,
                                                       (RampProfile*)(self->openKind == WARP_OPEN_FROM_MENU ? g_warpMarkRampFromMenu : g_warpMarkRamp), NULL);
            }
        }
    }
}

// The warp page's transform method: builds the page's transform with the camera zoom forced to
// WARP_PAGE_ZOOM (1.0, so the page ignores the zoom; PAL's 0.975), applies it, then restores the
// camera's zoom and zoom goal.
void ApplyWarpPageTransform(WarpPage* obj, Camera* cam, ScaledTransform* xf)
{
    ScaledTransform transform;
    Camera* camera = g_camera;
    f32 savedZoom = camera->fieldOfView;
    f32 savedZoomGoal = camera->fieldOfViewGoal;
    SnapCameraFieldOfView(camera, WARP_PAGE_ZOOM);
    BuildPlacedObjectTransform(obj, xf, &transform);
    BuildMatrixFromRotationAndTranslation(&cam->position, &cam->rotationMatrix, &transform.matrix);
    ApplyPlacedObjectTransform(obj, cam, &transform);
    SnapCameraFieldOfView(g_camera, savedZoom);
    g_camera->fieldOfViewGoal = savedZoomGoal;
}

// The warp page's notification handler: base handling, then when an animation finishes
// (notification 5, msg the player) the page moves on by mode: OPENING enters the mode it was opened
// for, WARPING lets the screen fade start the load, and CLOSING, when the close player is the one
// that finished, ends a fade that is fading in and closes the page.
void HandleWarpPageNotification(WarpPage* self, s32 kind, void* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind != OBJECT_NOTIFY_ANIMATION_ENDED) return;
    switch (self->mode) {
    case WARP_PAGE_OPENING:
        SetWarpPageMode(self, self->openKind);
        return;
    case WARP_PAGE_WARPING:
        SetScreenFadeMode(&g_screenFade, SCREEN_FADE_MODE_LOADING);
        return;
    case WARP_PAGE_CLOSING: {
        if ((AnimationPlayer*)msg != self->closePlayer) return;
        ScreenFade* fade = &g_screenFade;
        if (fade->mode == SCREEN_FADE_MODE_FADING_IN) {
            SetScreenFadeMode(fade, SCREEN_FADE_MODE_IDLE);
        }
        SetWarpPageMode(self, WARP_PAGE_CLOSED);
        return;
    }
    }
}

// Switches the warp page's mode (nothing if unchanged). Leaving OPENING or CLOSING stops its sound,
// leaving BROWSING hides the caption and shrinks every entry's rings away, leaving CLOSED puts the
// page in the world and sets each entry's available and cursor marks at once. Then it sets up the
// new mode; OPENING and CLOSING play the page's open or close animation and fall back to CLOSED
// without one.
void SetWarpPageMode(WarpPage* self, u32 next)
{
    s32 i;
    Animation* pageAnimation;
    s32 current = self->mode;
    if (current == (s32)next) {
        return;
    }
    // Leaving the old mode.
    switch (current) {
    case WARP_PAGE_OPENING:
    case WARP_PAGE_CLOSING:
        StopSoundRecord(self->sound, 0);
        break;
    case WARP_PAGE_BROWSING:
        if (self->warpChosen == 0) {
            g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
        }
        for (s32 n = 0; n < WARP_ENTRY_COUNT; n++) {
            self->entries[n].ringScaleTarget = 0;
        }
        break;
    // Leaving CLOSED: show the page and set each entry's lit and cursor marks at once.
    case WARP_PAGE_CLOSED: {
        self->desc->addToParent(self);
        for (s32 n = 0; n < WARP_ENTRY_COUNT; n++) {
            WarpEntry* entry = &self->entries[n];
            if (IsWarpEntryAvailable(self, n, NULL, NULL)) {
                entry->availableLevel = 1.0f;
                s32 cursorEntry;
                if (self->openKind == WARP_OPEN_FROM_FADE) {
                    cursorEntry = GetCurrentWarpEntry();
                } else {
                    cursorEntry = self->cursor;
                }
                if (n == cursorEntry) {
                    entry->cursorLevel = 1.0f;
                } else {
                    entry->cursorLevel = 0;
                }
            } else {
                entry->cursorLevel = 0;
                entry->availableLevel = 0;
            }
        }
        self->entries[WARP_ENTRY_HUB_GATE].cursorLevel = self->entries[WARP_ENTRY_HUB].cursorLevel;
        for (s32 n = 0; n < WARP_ENTRY_COUNT; n++) {
            WarpEntry* entry = &self->entries[n];
            PlacedObject* availableMark = entry->availableObject;
            PlacedObject* cursorMark = entry->cursorObject;
            if (availableMark) {
                availableMark->desc->addToParent(availableMark);
                EnsureObjectWorldNode(availableMark);
                availableMark->rampNode->rate = 0;
                availableMark->rampNode->level = entry->availableLevel;
            }
            if (cursorMark) {
                cursorMark->desc->addToParent(cursorMark);
                EnsureObjectWorldNode(cursorMark);
                cursorMark->rampNode->rate = 0;
                cursorMark->rampNode->level = entry->cursorLevel;
            }
        }
        break;
    }
    }
    // Entering the new mode.
    switch (next) {
    // OPENING: for a fade's warp, hold the warp's entry animation at its hub end (or, toward the
    // hub, the level being left's at its start); from the menu, hold the hub's at its start, mark
    // the reachable entries, show the cursor's caption and play the open sound; then the page's
    // open animation.
    case WARP_PAGE_OPENING: {
        if (self->openKind == WARP_OPEN_FROM_FADE) {
            s32 awayFromHub = self->cursor != WARP_ENTRY_HUB;
            Animation* animation = self->entries[awayFromHub ? self->cursor : GetCurrentWarpEntry()].animation;
            if (animation) {
                f32 startTime = 0;
                if (awayFromHub) {
                    startTime = animation->length;
                }
                ReplaceAnimationPlayer(animation, self, 0, (AnimationPlayer**)&self->entryPlayer, startTime, 0.0f);
            }
        } else {
            Animation* animation = self->entries[WARP_ENTRY_HUB].animation;
            if (animation) {
                ReplaceAnimationPlayer(animation, self, 0, (AnimationPlayer**)&self->entryPlayer, 0.0f, 0.0f);
            }
            SetWarpPageSelectedEntry(self, self->cursor);
            self->smoothPoint = self->targetPoint;
            SelectWarpPageEntry(self, self->cursor);
            SetScreenElementHoldTime(&g_copiedTextCaption, 0.0f);
            g_copiedTextCaption.vt->show(&g_copiedTextCaption);
            StartSoundEffect(SOUND_EFFECT_WARP_MAP_OPEN, (PlayingSound**)&self->sound, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
            // Entries 0 and 2 to 7 get the bright rings.
            for (i = 0; i < WARP_ENTRY_COUNT; i++) {
                WarpEntry* entry = &self->entries[i];
                s32 reachable = IsWarpEntryReachable(self, i);
                entry->reachable = reachable;
                s32 bright = 0;
                if (reachable != 0 && ((u32)(i - 2) < 6 || i == 0)) {
                    bright = 1;
                }
                entry->brightColors = bright;
                entry->ringScale = entry->ringScaleTarget = 0.0f;
            }
        }
        self->lastCursor = self->cursor;
        pageAnimation = self->openAnimation;
        if (pageAnimation != NULL) {
            goto playPageAnimation;
        }
        goto closeInstead;
    }
    // CLOSING: hide the caption (with the close sound when leaving by the menu), announce the
    // level a warp reached and play the close animation.
    case WARP_PAGE_CLOSING: {
        if (self->warpChosen == 0) {
            g_copiedTextCaption.vt->hide(&g_copiedTextCaption);
            if (self->openKind == WARP_OPEN_FROM_MENU) {
                StartSoundEffect(SOUND_EFFECT_WARP_MAP_CLOSE, (PlayingSound**)&self->sound, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
            }
        }
        AnnouncePendingWarpEntry(self);
        pageAnimation = self->closeAnimation;
        if (pageAnimation == NULL) {
            goto closeInstead;
        }
    playPageAnimation:
        ReplaceAnimationPlayer(pageAnimation, self, 0, &self->closePlayer, 0.0f, 1.0f);
        self->mode = next;
        goto stampTime;
    }
    // BROWSING: grow the rings of every entry but the selected one, where the marker stands.
    case WARP_PAGE_BROWSING:
        for (s32 n = 0; n < WARP_ENTRY_COUNT; n++) {
            if (n != self->selected) {
                self->entries[n].ringScaleTarget = 1.0f;
            }
        }
        self->mode = next;
        goto stampTime;
    case WARP_PAGE_WARPING:
        self->lastCursor = -1;
        break;
    // CLOSED: take the entries' marks off the page.
    case WARP_PAGE_CLOSED:
        for (i = 0; i < WARP_ENTRY_COUNT; i++) {
            PlacedObject* availableMark = self->entries[i].availableObject;
            PlacedObject* cursorMark = self->entries[i].cursorObject;
            if (availableMark) {
                if (availableMark->rampNode) {
                    RemoveObjectNodeFromWorld(availableMark->rampNode);
                }
                availableMark->desc->removeFromParent(availableMark);
            }
            if (cursorMark) {
                if (cursorMark->rampNode) {
                    RemoveObjectNodeFromWorld(cursorMark->rampNode);
                }
                cursorMark->desc->removeFromParent(cursorMark);
            }
        }
        break;
    default:
        break;
    }
setMode:
    self->mode = next;
stampTime:
    self->modeTime = g_gameClock.elapsed;
    return;
closeInstead:
    next = WARP_PAGE_CLOSED;
    goto setMode;
}

// Moves the warp page's cursor: while CLOSED or CLOSING it stores the cursor and the open kind and
// opens the page; while BROWSING it stores the cursor and starts WARPING when a fade asks for it
// (the map-style fade's FADING_OUT, after the player confirmed in HandleWarpMenuInput).
void SetWarpCursor(WarpPage* self, s32 cursor, s32 openKind)
{
    switch (self->mode) {
    case WARP_PAGE_CLOSED:
    case WARP_PAGE_CLOSING:
        self->cursor = cursor;
        self->openKind = openKind;
        SetWarpPageMode(self, WARP_PAGE_OPENING);
        return;
    case WARP_PAGE_BROWSING:
        self->cursor = cursor;
        if (openKind == WARP_OPEN_FROM_FADE) {
            SetWarpPageMode(self, WARP_PAGE_WARPING);
        }
        return;
    }
}

// Starts closing the warp page when it is OPENING or BROWSING (SetWarpMenuOpen, on leaving the
// map without a warp).
void BeginWarpPageClose(WarpPage* self)
{
    s32 mode = self->mode;
    if (mode < WARP_PAGE_WARPING) {
        if (mode > WARP_PAGE_CLOSED) {
            SetWarpPageMode(self, WARP_PAGE_CLOSING);
        }
    }
}

// The directions of a warp cursor table's columns (g_warpCursorTables): each row is an entry, each
// column the entry the cursor moves to that way (-1 for none).
enum WarpCursorDirection { WARP_CURSOR_UP = 0, WARP_CURSOR_DOWN = 1, WARP_CURSOR_LEFT = 2, WARP_CURSOR_RIGHT = 3 };

// Moves the warp page's cursor one way (a WarpCursorDirection) through the slot's cursor table to
// the next reachable entry, skipping the unreachable ones, and plays the move sound; the refuse
// sound if there is none or the slot has no table.
void MoveWarpCursor(WarpPage* self, s32 direction)
{
    s32 (*table)[4] = g_warpCursorTables[self->slot];
    if (table == NULL) {
        StartSoundEffect(SOUND_EFFECT_MENU_REFUSE, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
        return;
    }
    s32 next = table[self->cursor][direction];
    while (next != -1 && self->entries[next].reachable == 0) {
        next = table[next][direction];
    }
    if (next != -1 && self->entries[next].reachable != 0) {
        SetWarpCursor(self, next, WARP_OPEN_FROM_MENU);
        StartSoundEffect(SOUND_EFFECT_MENU_MOVE, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
    } else {
        StartSoundEffect(SOUND_EFFECT_MENU_REFUSE, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
    }
}

// Gives in out the screen position (in 640 by SCREEN_HEIGHT units) of one of an entry's two anchor
// objects (the second when useSecond is set): its point is taken into the page's frame, then the
// camera's, and projected; the screen center if the entry has no such object.
void ProjectWarpEntryToScreen(WarpPage* self, s32 entry, s32 useSecond, f32* out)
{
    Vec4 point;
    BaseObject* anchor;
    if (useSecond != 0) {
        anchor = (BaseObject*)self->entries[entry].secondAnchor;
    } else {
        anchor = (BaseObject*)self->entries[entry].firstAnchor;
    }
    if (anchor != NULL) {
        TransformPointBetweenFrames((PlacedObject*)anchor->parent, self, (Vec4*)&((TransformObject*)anchor)->pos, &point);
        Camera* camera = g_camera;
        Vu0::Q(point) = Vu0::Rotate(camera->rotationMatrix, Vu0::Q(point));
        Vu0::Q(point) = Vu0::Add(Vu0::Q(camera->position), Vu0::Q(point));
        ProjectPointToCamera(camera, &point, out);
        // From -1..1 (y up) to pixels (y down).
        out[0] = out[0] * 320.0f + 320.0f;
        out[1] = out[1] * -SCREEN_CENTER_Y + SCREEN_CENTER_Y;
    } else {
        out[0] = 320.0f;
        out[1] = SCREEN_CENTER_Y;
    }
}

// Makes the entry the selected one: the marker's target point becomes the entry's first anchor
// in the page's frame (or the origin), the entry's rings shrink away and the previous selection's
// grow back.
void SetWarpPageSelectedEntry(WarpPage* self, s32 entry)
{
    if (self->selected == entry) {
        return;
    }
    BaseObject* anchor = (BaseObject*)self->entries[entry].firstAnchor;
    if (anchor != NULL) {
        TransformPointBetweenFrames((PlacedObject*)anchor->parent, self, (Vec4*)&((TransformObject*)anchor)->pos, &self->targetPoint);
    } else {
        self->targetPoint = g_zeroVector;
    }
    self->entries[entry].ringScaleTarget = 0;
    s32 previous = self->selected;
    if (previous != -1) {
        self->entries[previous].ringScaleTarget = 1.0f;
    }
    self->selected = entry;
}

#ifndef VERSION_EU
// US only: PAL's InitWarpMenu sets no hint text.
extern const char g_warpMenuHint[40] = "&2T&. : Back\n&2(&. : Move\n&2X&. : Warp";
#endif
// The map screen list's set-up method (g_mapScreenList): the hint text ("Back / Move / Warp") in
// the warp text style, shown for good at 0.6 scale, with no map page yet. PAL sets neither the
// style nor the hint.
void InitWarpMenu(WarpPageList* self)
{
    SetupScreenElementText(self);
#ifndef VERSION_EU
    if (IsFontLoaded(FONT_ID_COUNTER) != 0) {
        self->frame = &g_warpTextStyle;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
#endif
    SetScreenElementHoldTime(self, 0.0f);
    SetScreenElementScale(self, 0.6f);
    self->color.word = 0xDF7F7F7F;
#ifndef VERSION_EU
    self->vt->setText(self, g_warpMenuHint);
#endif
    self->current = NULL;
    FillMemory(self->nodes, 0, sizeof(self->nodes));
}

// The buttons that leave the map.
#define WARP_MENU_BACK_BUTTONS (PAD_BUTTON_TRIANGLE | PAD_BUTTON_SELECT | PAD_BUTTON_START)

// Its pad handler: the map's input while it is open on a page that is BROWSING: Triangle, Select
// or Start (or a missing pad, PAD_MODE_SEARCHING) closes it, the d-pad moves the cursor between
// entries (MoveWarpCursor), Cross on an available entry other than the player's own marks the warp
// chosen, closes the map and starts a map-style fade to that level (StartLevelFade, arrival -1: the
// level's map arrival point, FindArrivalPoint), on an unavailable one gives the refusal sound, and
// on the player's own entry only closes the map. Each call also eases its scale toward
// g_warpMenuUnavailableScale over an entry that cannot be warped to (1 otherwise); nothing reads it.
void HandleWarpMenuInput(WarpPageList* self, PadRecord* pad)
{
    s32 place[2];   // the cursor entry's episode and level
    s32 available;
    s32 stepX;
    s32 stepY;

    if (self->current == NULL) return;
    if (self->current->mode != WARP_PAGE_BROWSING) return;
    if (self->current->warpChosen != 0) return;
    if ((pad->pressed & WARP_MENU_BACK_BUTTONS) != 0 || pad->connectionMode == PAD_MODE_SEARCHING) {
        PopStackElement(&g_elementStack);
        ClearPadPressedBits(&g_padRecord, WARP_MENU_BACK_BUTTONS);
        return;
    }
    if (self->mode != self->current->mode) return;

    available = IsWarpEntryAvailable(self->current, self->current->cursor, &place[0], &place[1]);
    stepX = GetPadHorizontalStep(pad);
    stepY = GetPadVerticalStep(pad);
    pad->nextStepTimeX = g_gameClock.elapsed + pad->stepDelayX;
    pad->nextStepTimeY = g_gameClock.elapsed + pad->stepDelayY;

    if (stepY < 0) {
        MoveWarpCursor(self->current, WARP_CURSOR_UP);
    } else if (stepY > 0) {
        MoveWarpCursor(self->current, WARP_CURSOR_DOWN);
    } else if (stepX < 0) {
        MoveWarpCursor(self->current, WARP_CURSOR_LEFT);
    } else if (stepX > 0) {
        MoveWarpCursor(self->current, WARP_CURSOR_RIGHT);
    } else if ((pad->pressed & PAD_BUTTON_CROSS) != 0) {
        ClearPadPressedBits(&g_padRecord, PAD_BUTTON_CROSS);
        if (self->current->cursor != GetCurrentWarpEntry()) {
            if (available != 0) {
                const IdentityKey* levelKey = LookupLevelInfo(LEVEL_KEY(place[0], place[1]));
                self->current->warpChosen = 1;
                PopStackElement(&g_elementStack);
                StartLevelFade(levelKey, -1, SCREEN_FADE_STYLE_MAP);
            } else {
                StartSoundEffect(SOUND_EFFECT_MENU_REFUSE, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
            }
        } else {
            PopStackElement(&g_elementStack);
        }
    }

    if (available != 0) {
        self->scaleTarget = 1.0f;
    } else {
        self->scaleTarget = g_warpMenuUnavailableScale;
    }
    self->scale = ApproachValueWithRamp(self->scale, self->scaleTarget, g_gameClock.step, (RampProfile*)g_warpMarkRampFromMenu, NULL);
}

// Its top-of-stack notice (setTopOfStack): opening hides the other elements, puts the cursor on the
// player's level (from the hideout: the hub's entry, or 0 while the hub is not entered) and stops
// the game clock (ELEMENT_STACK_WARP_MENU); closing, unless a warp was chosen, plays the page's
// close and resumes play (ELEMENT_STACK_PLAY, which in the hideout stands for the hideout's state).
// The level music of A Deadly Dance (LEVEL_KEY_DEADLY_DANCE) pauses meanwhile.
void SetWarpMenuOpen(WarpPageList* self, s32 open)
{
    if ((open != 0) != (self->open == 0)) return;
    if (open != 0) {
        HideScreenElements();
        s32 entry = GetCurrentWarpEntry();
        if (entry == WARP_ENTRY_HIDEOUT) {
            entry = (IsWarpEntryAvailable(self->current, WARP_ENTRY_HUB, NULL, NULL) != 0);
        }
        SetWarpCursor(self->current, entry, WARP_OPEN_FROM_MENU);
        self->scaleTarget = 1.0f;
        self->scale = 1.0f;
        Animation* animation = self->current->openAnimation;
        if (animation != NULL) {
            SetScreenElementSlideInTime(self, animation->length);
        }
        GameProgress* progress = g_saveData;
        if (LEVEL_KEY(progress->episodeIndex, progress->levelIndex) == LEVEL_KEY_DEADLY_DANCE) {
            PauseLevelMusic();
        }
        self->vt->show(self);
        SetPadSelectFlags(PAD_SELECT_MENU);
        ResetPadStepRepeat(&g_padRecord);
        SetElementStackState(&g_elementStack, ELEMENT_STACK_WARP_MENU);
    } else {
        self->vt->hide(self);
        if (self->current->warpChosen == 0) {
            BeginWarpPageClose(self->current);
            Animation* animation = self->current->closeAnimation;
            if (animation != NULL) {
                SetScreenElementSlideOutTime(self, animation->length);
            }
            ClearPadSelectFlags(PAD_SELECT_MENU);
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
            GameProgress* progress = g_saveData;
            if (LEVEL_KEY(progress->episodeIndex, progress->levelIndex) == LEVEL_KEY_DEADLY_DANCE) {
                ResumeLevelMusic();
            }
        }
    }
    self->open = open;
}

// DrawColoredCircle's flags.
enum CircleFlag {
    CIRCLE_ADDITIVE = 0x1,              // added to the frame instead of blended over it
    CIRCLE_CLEAR_ALTERNATE_RIM = 0x2,   // every other rim point transparent black
};

// Draws a filled circle as a triangle fan of n segments from angle on: c1 at the center, c2 on the
// rim (CircleFlag bits).
void DrawColoredCircle(f32 cx, f32 cy, f32 radius, f32 angle, s32 n, const u32* c1, const u32* c2, s32 flags)
{
    FanPoint rim;   // the rim point, and the transparent black of the alternate rim points
    s32 i;
    f32 step = TWO_PI / (f32)n;   // 2 pi / n
    // The alpha test never passes but still writes the frame (no depth); the depth test always
    // passes; normal or additive blend.
    BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    AddGifRegisterWrite(&g_gsPacketWriter, GS_ALPHA_1, (flags & CIRCLE_ADDITIVE) ? GS_ALPHA(GS_BLEND_SOURCE, GS_BLEND_ZERO, GS_BLEND_SOURCE, GS_BLEND_DEST) : GS_ALPHA_NORMAL);
    // The fan: the center, then n + 1 rim points (the last closes it). Screen pixels go to GS
    // coordinates (x + 2048 - 320, y / 2.2 + 2048 - 112, in 1/16 pixel; PAL's y * 0.546 + 2048 - 128).
    BeginGifTag(&g_gsPacketWriter, GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_BLEND, 2, GIF_REGS2(GIF_REG_RGBAQ, GIF_REG_XYZF2));
    AddGifRgbaEntry(&g_gsPacketWriter, *c1);
    AddGifXyzfEntry(&g_gsPacketWriter, (u32)ScreenToGs::X(cx),
                  (u32)ScreenToGs::Y(cy), 0, 0);
    rim.k = 0;
    for (i = 0; i < n + 1; i++) {
        ComputeSinCos(WrapAngle(angle), &rim.x, &rim.y);
        rim.x = rim.x * radius + cx;
        rim.y = rim.y * radius + cy;
        if ((i & 1) && (flags & CIRCLE_CLEAR_ALTERNATE_RIM)) {
            AddGifRgbaEntry(&g_gsPacketWriter, rim.k);
        } else {
            AddGifRgbaEntry(&g_gsPacketWriter, *c2);
        }
        angle += step;
        AddGifXyzfEntry(&g_gsPacketWriter, (u32)ScreenToGs::X(rim.x),
                      (u32)ScreenToGs::Y(rim.y), 0, 0);
    }
}

// A color of the warp map, built from its channels; DrawColoredCircle takes its word.
struct WarpColor : Rgba {
    WarpColor() {}
    WarpColor(u8 r_, u8 g_, u8 b_, u8 a_)
    {
        r = r_;
        g = g_;
        b = b_;
        a = a_;
    }
};

// Its draw method: the map's cursor ring and its marker on the selected entry, then two counter-
// spinning rings on each reachable entry (green on entries 0 and 2 to 7, gray on the rest) and,
// on levels that have a treasure key (LEVEL_FLAG_KEY in g_levelInfos), a glyph of font 3: "k" once
// the save has the key, else "l" [inference: a found and an empty key icon]. Vaults and sprints
// get no glyph here.
void DrawWarpMenu(WarpPageList* self)
{
    if (self->current == NULL) {
        return;
    }
    // Draw with the camera zoom at 1, as the page itself is (ApplyWarpPageTransform).
    Camera* camera = g_camera;
    f32 savedZoom = camera->fieldOfView;
    f32 savedZoomGoal = camera->fieldOfViewGoal;
    SnapCameraFieldOfView(camera, 1.0f);
    // The marker: a dark spinning shadow ring under the pulsing triangle set, at the smoothed point.
    if (g_coloredTriangleSet != NULL) {
        Vec4 v;
        f32 out[2];
        WarpColor inner;
        WarpColor outer;
        f32 fade = self->blend * self->blend;
        Vu0::Q(v) = Vu0::Q(self->current->smoothPoint);
        Camera* view = g_camera;
        Vu0::Q(v) = Vu0::Rotate(view->rotationMatrix, Vu0::Q(v));
        Vu0::Q(v) = Vu0::Add(Vu0::Q(view->position), Vu0::Q(v));
        ProjectPointToCamera(view, &v, out);
        out[0] = out[0] * 320.0f + 320.0f;
        out[1] = out[1] * -SCREEN_CENTER_Y + SCREEN_CENTER_Y;
        inner.r = 0;
        inner.g = 0;
        inner.b = 0;
        inner.a = (u8)(s32)(fade * 145.0f);
        outer.r = 0;
        outer.g = 0;
        outer.b = 0;
        outer.a = 0;
        DrawColoredCircle(out[0], out[1], 40.0f, WrapAngle(g_gameClock.elapsed), 12, &inner.word, &outer.word, CIRCLE_CLEAR_ALTERNATE_RIM);
        f32 pulse = Sine(g_gameClock.elapsed * 10.0f);
        DrawTriangleGroups(g_coloredTriangleSet, out[0], out[1], pulse * 0.2f + 1.0f, fade);
    }
    // Each reachable entry: two counter-spinning rings and, on a level with a key, its key glyph.
    for (s32 i = 0; i < WARP_ENTRY_COUNT; i++) {
        WarpEntry* entry = &self->current->entries[i];
        if (entry->reachable == 0) {
            continue;
        }
        WarpColor c0, c1, c2;
        if (entry->brightColors != 0) {
            c0 = WarpColor(0x9F, 0xFF, 0xE8, 0x4B);
            c1 = WarpColor(0x5C, 0xFF, 0xB6, 0);
            c2 = WarpColor(0x19, 0xFF, 0x64, 0);
        } else {
            c0 = WarpColor(0xE8, 0xE8, 0xE8, 0x4B);
            c1 = WarpColor(0xB6, 0xB6, 0xB6, 0);
            c2 = WarpColor(0x4B, 0x4B, 0x4B, 0);
        }
        f32 pos[2];
        ProjectWarpEntryToScreen(self->current, i, 0, pos);
        f32 size = entry->ringScale * self->blend;
        // Full-size rings of a key level whose key is not found yet pulse.
        if (AreFloatsNearlyEqual(size, 1.0f, 0.0001f) && i < WARP_ENTRY_LEVEL_COUNT) {
            s32 slot = self->current->slot;
            if ((GetLevelFlags(LEVEL_KEY(slot, i)) & LEVEL_FLAG_KEY)
                && !(g_saveData->episodes[slot].levels[i].flags & LEVEL_FLAG_KEY)) {
                size = Sine(g_gameClock.elapsed * 20.0f) * 0.2f + 0.8f;
            }
        }
        Rgba a = c0;
        Rgba b = c1;
        DrawColoredCircle(pos[0], pos[1], size * g_warpCircleScale, entry->phase, 14, &a.word, &b.word, CIRCLE_ADDITIVE | CIRCLE_CLEAR_ALTERNATE_RIM);
        b = c0;
        a = c1;
        DrawColoredCircle(pos[0], pos[1], size * g_warpInnerCircleScale, -entry->phase, 10, &b.word, &a.word, CIRCLE_ADDITIVE | CIRCLE_CLEAR_ALTERNATE_RIM);
        if (i < WARP_ENTRY_LEVEL_COUNT) {
            s32 slot = self->current->slot;
            if (GetLevelFlags(LEVEL_KEY(slot, i)) & LEVEL_FLAG_KEY) {
                f32 scale = entry->ringScale;
                s32 flags = g_saveData->episodes[slot].levels[i].flags;
                Font* font = GetFontById(FONT_ID_FALLBACK_A);
                f32 fontScale = g_warpKeyGlyphScale * scale;
                PushFontScale(font, fontScale, fontScale);
                LayoutBuilder layout;
                f32 x = pos[0];
                f32 y = pos[1];
                b = self->color;
                b.a = 0xFF;
                s32 held = b.word;
                layout.Pos(x, y);
                layout.Size(0.0f, 0.0f);
                Rgba colorWord;
                colorWord.word = held;
                layout.Color(&colorWord);
#ifdef VERSION_EU
                layout.SetHorizontalAlign(TEXT_ALIGN_START);
                layout.SetVerticalAlign(TEXT_ALIGN_CENTER);
                layout.SetVerticalPlacement(1);
                DrawFontString(font, (u8*)((flags & LEVEL_FLAG_KEY) ? "k" : "l"), &layout, NULL, &g_gsPacketWriter);
#else
                layout.SetHorizontalAlign(TEXT_ALIGN_CENTER);
                layout.SetVerticalAlign(TEXT_ALIGN_CENTER);
                DrawFontString(font, (flags & LEVEL_FLAG_KEY) ? "k" : "l", &layout, NULL, &g_gsPacketWriter);
#endif
                PopFontScale(font);
            }
        }
    }
    SnapCameraFieldOfView(g_camera, savedZoom);
    g_camera->fieldOfViewGoal = savedZoomGoal;
}
