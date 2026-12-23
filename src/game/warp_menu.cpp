// SPDX-License-Identifier: CC0-1.0
// The warp map: the warp page of an episode, its entries and cursor, and the warp menu that opens
// it, from Select or the pause menu's View Map.
#include "common.h"
#include "animation.h"
#include "camera.h"
#include "element_stack.h"
#include "game_clock.h"
#include "game_progress.h"
#include "gs_color.h"
#include "gs_registers.h"
#include "menu_text.h"
#include "level_data_ids.h"
#include "list_iter.h"
#include "list_walk.h"
#include "math_constants.h"
#include "object_finder.h"
#include "object_link.h"
#include "pad_record.h"
#include "faded_transform.h"
#include "screen_fade.h"
#include "screen_to_gs.h"
#include "sound_effect.h"
#include "sound_effect_id.h"
#include "transform_object.h"
#include "unaligned_word.h"
#include "vu0.h"
#include "warp_page.h"
#include "screen_element.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/raccoon_logo.h"
#include "functions/effect_spawner.h"
#include "functions/element_stack.h"
#include "functions/font.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/math_helpers.h"
#include "functions/matrix.h"
#include "functions/memory_set.h"
#include "functions/object_list.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/render_frame.h"
#include "functions/screen_element.h"
#include "functions/screen_element_set.h"
#include "functions/screen_fade.h"
#include "functions/sine.h"
#include "functions/sound_system.h"
#include "functions/warp_menu.h"

// The field of view the warp page is drawn at (DrawWarpPageTree).
#ifdef VERSION_EU
#define WARP_PAGE_FIELD_OF_VIEW 0.975f
#else
#define WARP_PAGE_FIELD_OF_VIEW 1.0f
#endif

// What WarpMenu::cursorScale eases to over an entry that cannot be warped to (1 over one that can).
f32 g_warpMenuUnavailableScale = 0.5f;
// By episode, the flag (EpisodeProgress::flags) that the key lock on the hub's gate sets once it is
// open; the last episode has no hub.
s32 g_warpHubGateFlags[] = {
    0, EPISODE_FLAG_KEY_LOCK(0), EPISODE_FLAG_KEY_LOCK(1), EPISODE_FLAG_KEY_LOCK(1), EPISODE_FLAG_KEY_LOCK(1), 0
};
// The page's open and close animations, and each entry's animation, picture, highlight and anchors.
ObjectLink g_warpPageLinks[] = {
    { OBJECT_LINK_OPTIONAL, WARP_OPEN_CLIP, offsetof(WarpPage, openAnimation) },
    { OBJECT_LINK_OPTIONAL, WARP_CLOSE_CLIP, offsetof(WarpPage, closeAnimation) },
    { OBJECT_LINK_OPTIONAL, WARP_INTRO_CLIP, offsetof(WarpPage, entries[WARP_ENTRY_INTRO].animation) },
    { OBJECT_LINK_OPTIONAL, WARP_HUB_CLIP, offsetof(WarpPage, entries[WARP_ENTRY_HUB].animation) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_1_CLIP, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL].animation) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_2_CLIP, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 1].animation) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_3_CLIP, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 2].animation) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_4_CLIP, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 3].animation) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_5_CLIP, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 4].animation) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_6_CLIP, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 5].animation) },
    { OBJECT_LINK_OPTIONAL, WARP_BOSS_CLIP, offsetof(WarpPage, entries[WARP_ENTRY_BOSS].animation) },
    { OBJECT_LINK_OPTIONAL, WARP_HIDEOUT_CLIP, offsetof(WarpPage, entries[WARP_ENTRY_HIDEOUT].animation) },
    { OBJECT_LINK_OPTIONAL, WARP_INTRO_HIGHLIGHT_ID, offsetof(WarpPage, entries[WARP_ENTRY_INTRO].highlight) },
    { OBJECT_LINK_OPTIONAL, WARP_HUB_HIGHLIGHT_ID, offsetof(WarpPage, entries[WARP_ENTRY_HUB].highlight) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_1_HIGHLIGHT_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL].highlight) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_2_HIGHLIGHT_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 1].highlight) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_3_HIGHLIGHT_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 2].highlight) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_4_HIGHLIGHT_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 3].highlight) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_5_HIGHLIGHT_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 4].highlight) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_6_HIGHLIGHT_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 5].highlight) },
    { OBJECT_LINK_OPTIONAL, WARP_BOSS_HIGHLIGHT_ID, offsetof(WarpPage, entries[WARP_ENTRY_BOSS].highlight) },
    { OBJECT_LINK_OPTIONAL, WARP_HIDEOUT_HIGHLIGHT_ID, offsetof(WarpPage, entries[WARP_ENTRY_HIDEOUT].highlight) },
    { OBJECT_LINK_OPTIONAL, WARP_HUB_GATE_HIGHLIGHT_ID, offsetof(WarpPage, entries[WARP_ENTRY_HUB_GATE].highlight) },
    { OBJECT_LINK_OPTIONAL, WARP_INTRO_PICTURE_ID, offsetof(WarpPage, entries[WARP_ENTRY_INTRO].picture) },
    { OBJECT_LINK_OPTIONAL, WARP_HUB_PICTURE_ID, offsetof(WarpPage, entries[WARP_ENTRY_HUB].picture) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_1_PICTURE_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL].picture) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_2_PICTURE_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 1].picture) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_3_PICTURE_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 2].picture) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_4_PICTURE_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 3].picture) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_5_PICTURE_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 4].picture) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_6_PICTURE_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 5].picture) },
    { OBJECT_LINK_OPTIONAL, WARP_BOSS_PICTURE_ID, offsetof(WarpPage, entries[WARP_ENTRY_BOSS].picture) },
    { OBJECT_LINK_OPTIONAL, WARP_HIDEOUT_PICTURE_ID, offsetof(WarpPage, entries[WARP_ENTRY_HIDEOUT].picture) },
    { OBJECT_LINK_OPTIONAL, WARP_HUB_GATE_PICTURE_ID, offsetof(WarpPage, entries[WARP_ENTRY_HUB_GATE].picture) },
    { OBJECT_LINK_OPTIONAL, WARP_INTRO_SIDE_ID, offsetof(WarpPage, entries[WARP_ENTRY_INTRO].sideAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_1_SIDE_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL].sideAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_2_SIDE_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 1].sideAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_3_SIDE_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 2].sideAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_4_SIDE_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 3].sideAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_5_SIDE_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 4].sideAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_6_SIDE_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 5].sideAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_BOSS_SIDE_ID, offsetof(WarpPage, entries[WARP_ENTRY_BOSS].sideAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_INTRO_RING_ID, offsetof(WarpPage, entries[WARP_ENTRY_INTRO].ringAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_HUB_RING_ID, offsetof(WarpPage, entries[WARP_ENTRY_HUB].ringAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_1_RING_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL].ringAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_2_RING_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 1].ringAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_3_RING_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 2].ringAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_4_RING_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 3].ringAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_5_RING_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 4].ringAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_KEY_LEVEL_6_RING_ID, offsetof(WarpPage, entries[WARP_ENTRY_FIRST_KEY_LEVEL + 5].ringAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_BOSS_RING_ID, offsetof(WarpPage, entries[WARP_ENTRY_BOSS].ringAnchor) },
    { OBJECT_LINK_OPTIONAL, WARP_HIDEOUT_RING_ID, offsetof(WarpPage, entries[WARP_ENTRY_HIDEOUT].ringAnchor) },
};
s32 g_pendingWarpEntry = WARP_ENTRY_NONE;
RampProfile g_warpMarkerRamp = { 600.0f, 0.0f, 0.25f, 0.0f };
RampProfile g_warpRingScaleRamp = { 2.0f, 0.0f, 0.1f, 0.0f };
RampProfile g_warpPictureRampFromMenu = { 2.0f, 0.0f, 0.1f, 0.0f };
RampProfile g_warpPictureRampFromFade = { 1.0f, 0.0f, 0.2f, 0.0f };
// Where the cursor goes from each entry of an episode's map: up, down, left, right.
WarpCursorMoves g_tideOfTerrorWarpCursors[] = {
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
WarpCursorMoves g_sunsetSnakeEyesWarpCursors[] = {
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
WarpCursorMoves g_viciousVoodooWarpCursors[] = {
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
WarpCursorMoves g_fireInTheSkyWarpCursors[] = {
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
WarpCursorMoves g_coldHeartOfHateWarpCursors[] = {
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
// By episode.
WarpCursorMoves* g_warpCursorTables[EPISODE_COUNT] = {
    NULL, g_tideOfTerrorWarpCursors, g_sunsetSnakeEyesWarpCursors, g_viciousVoodooWarpCursors,
    g_fireInTheSkyWarpCursors, g_coldHeartOfHateWarpCursors
};
#ifndef VERSION_EU
// The frame of the button hints, which PAL's map does not show.
BuiltFrameStyle g_warpMenuStyle(FRAME_BOX_SHADED, 2, 1, 0.3f);
#endif
f32 g_warpKeyIconScale = 0.3f;
f32 g_warpUnusedIconScale = 0.3f;
f32 g_warpUnusedHintScale = 0.6f;
f32 g_warpRingRadius = 24.0f;       // in screen units
f32 g_warpInnerRingRadius = g_warpRingRadius * 0.75f;
s32 g_pendingWarpEntryReversed = 0;
// Who made the build, and when.
char g_builderText[] = "jojo";
#ifdef VERSION_EU
#define BUILD_DATE "11/21/02 21:05"
#define BUILD_STAMP "1121.2105"
#else
#define BUILD_DATE "08/24/02 22:06"
#define BUILD_STAMP "0824.2206"
#endif
char g_buildDateText[16] = BUILD_DATE;
char g_buildStampText[12] = BUILD_STAMP;

// Returns the warp entry the player is at: the current level's, or the hideout's in the hideout.
s32 GetCurrentWarpEntry(void)
{
    if (g_elementStack.resumeState != ELEMENT_STACK_HIDEOUT) {
        return g_saveData->levelIndex;
    }
    return WARP_ENTRY_HIDEOUT;
}

// Returns the level index of an entry, or -1 for the entries that are no level of the page's episode.
static inline s32 GetWarpEntryLevel(s32 entry)
{
    if (entry >= WARP_ENTRY_LEVEL_COUNT) {
        return -1;
    }
    return entry;
}

// Returns whether an entry can be warped to: a level once it has been entered, the hub gate once the hub has been
// entered and the gate's lock is open, the hideout always. The last episode has no levels 1 and 7. Sets
// *outEpisode and *outLevel, unless null, to the entry's episode and level (the US version leaves them undefined
// for the hub gate).
s32 IsWarpEntryAvailable(WarpPage* self, s32 entry, s32* outEpisode, s32* outLevel)
{
#ifdef VERSION_EU
    s32 episode = -1;
    s32 level = -1;
    s32 available = 0;
#else
    s32 available = 0;
    s32 episode;
    s32 level;
#endif
    if (entry == WARP_ENTRY_HIDEOUT) {
        episode = EPISODE_PROLOGUE;
        level = LEVEL_INDEX_HIDEOUT;
        available = 1;
    } else {
        s32 pageEpisode = self->episode;
        s32 exists = 1;
        if (pageEpisode == EPISODE_LAST && (entry == WARP_ENTRY_HUB || entry == WARP_ENTRY_LAST_KEY_LEVEL)) {
            exists = 0;
        }
        if (entry == WARP_ENTRY_HUB_GATE) {
            if (exists && g_saveData->episodes[pageEpisode].levels[WARP_ENTRY_HUB].flags & LEVEL_FLAG_VISITED) {
                available = (g_saveData->episodes[pageEpisode].flags & g_warpHubGateFlags[pageEpisode]) != 0;
            }
        } else {
            level = GetWarpEntryLevel(entry);
            episode = pageEpisode;
            available = 0;
            if (exists) {
                available = g_saveData->episodes[episode].levels[level].flags & LEVEL_FLAG_VISITED;
            }
        }
    }
    if (outEpisode) {
        *outEpisode = episode;
    }
    if (outLevel) {
        *outLevel = level;
    }
    return available;
}

// Each hub's first key level behind its gate.
#define TIDE_OF_TERROR_FIRST_GATED_LEVEL 6
#define OTHER_FIRST_GATED_LEVEL 5

// Returns whether the cursor may stop on the entry: on one that is available, and on a key level that has
// not been entered yet but whose part of the hub is open. Such a level is shown, but
// HandleWarpMenuInput refuses it.
s32 IsWarpEntryReachable(WarpPage* page, s32 entry)
{
    if (entry == WARP_ENTRY_HUB_GATE) {
        return 0;
    }
    s32 reachable = IsWarpEntryAvailable(page, entry, NULL, NULL);
    if (reachable == 0) {
        switch (page->episode) {
        case EPISODE_TIDE_OF_TERROR:
            if (entry >= WARP_ENTRY_FIRST_KEY_LEVEL) {
                if (entry < TIDE_OF_TERROR_FIRST_GATED_LEVEL) {
                    reachable = IsWarpEntryAvailable(page, WARP_ENTRY_HUB, NULL, NULL);
                } else if (entry < WARP_ENTRY_BOSS) {
                    reachable = IsWarpEntryAvailable(page, WARP_ENTRY_HUB_GATE, NULL, NULL);
                }
            }
            break;
        case EPISODE_SUNSET_SNAKE_EYES:
        case EPISODE_VICIOUS_VOODOO:
        case EPISODE_FIRE_IN_THE_SKY:
            if (entry >= WARP_ENTRY_FIRST_KEY_LEVEL) {
                if (entry < OTHER_FIRST_GATED_LEVEL) {
                    reachable = IsWarpEntryAvailable(page, WARP_ENTRY_HUB, NULL, NULL);
                } else if (entry < WARP_ENTRY_BOSS) {
                    reachable = IsWarpEntryAvailable(page, WARP_ENTRY_HUB_GATE, NULL, NULL);
                }
            }
            break;
        }
    }
    return reachable;
}

// Starts the warp page: enters it in the warp menu, and in an episode's level makes it the menu's current page.
// Its id tells the episode (the hideout holds a page of each); any other id means the current one.
void StartWarpPage(WarpPage* self)
{
    StartPlacedObject(self);
    self->flags = (self->flags & ~PLACED_FLAG_GROUP_MODE_MASK) | PLACED_FLAG_GROUP_FORCE_ON;
    if (g_saveData->episodeIndex != EPISODE_PROLOGUE) {
        WarpMenu* menu = &g_warpMenu;
        STORE_POINTER(&menu->current, self);
    }
    switch (self->id) {
    case WARP_PAGE_EPISODE_1: self->episode = EPISODE_TIDE_OF_TERROR; break;
    case WARP_PAGE_EPISODE_2: self->episode = EPISODE_SUNSET_SNAKE_EYES; break;
    case WARP_PAGE_EPISODE_3: self->episode = EPISODE_VICIOUS_VOODOO; break;
    case WARP_PAGE_EPISODE_4: self->episode = EPISODE_FIRE_IN_THE_SKY; break;
    case WARP_PAGE_EPISODE_5: self->episode = EPISODE_COLD_HEART_OF_HATE; break;
    default: self->episode = g_saveData->episodeIndex; break;
    }
    g_warpMenu.pages[self->episode] = self;
}

// Resolves the warp page's links, starts its child objects, and sets each entry's rings spinning from a random
// angle.
void PostLoadWarpPage(WarpPage* self)
{
    ListFrame walk;
    BaseObject* child;

    PostLoadPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_warpPageLinks), g_warpPageLinks);
    BeginListWalk(&walk, &self->children);
    while ((child = NextInList<BaseObject>(&walk))) {
        StartAndDetachObject(child);
    }
    for (s32 i = 0; i < WARP_ENTRY_COUNT; i++) {
        WarpEntry* entry = &self->entries[i];
        entry->ringScale = entry->ringScaleTarget = 0.0f;
        entry->spinAngle = RandomFloatInRange(0.0f, TWO_PI);
        entry->spinSpeed = RandomFloatInRange(0.5f, 0.7f);
    }
    self->selected = WARP_ENTRY_NONE;
    EndListWalk(&walk);
}

// Shows the entry's level name in the caption and makes it the selected entry.
void SelectWarpPageEntry(WarpPage* self, s32 entry)
{
    if (entry == WARP_ENTRY_HIDEOUT) {
#ifdef VERSION_EU
        SetElementWideTextToLevel(&g_locationCaption, EPISODE_PROLOGUE, LEVEL_INDEX_HIDEOUT);
#else
        SetElementTextToLevel(&g_locationCaption, EPISODE_PROLOGUE, LEVEL_INDEX_HIDEOUT);
#endif
    } else {
        LocationCaption* caption = &g_locationCaption;
        s32 level = GetWarpEntryLevel(entry);
#ifdef VERSION_EU
        SetElementWideTextToLevel(caption, self->episode, level);
#else
        SetElementTextToLevel(caption, self->episode, level);
#endif
    }
    MoveWarpMarkerToEntry(self, entry);
}

// Remembers the entry whose animation a warp plays, and whether it plays in reverse, for the page of the
// level the warp loads (AnnouncePendingWarpEntry).
void SetPendingWarpEntry(WarpPage* self, s32 entry, s32 reversed)
{
    g_pendingWarpEntry = entry;
    g_pendingWarpEntryReversed = reversed;
}

// When the page closes after a warp: announces the level now being played, and holds the map where
// the warp left it for the close animation.
void AnnouncePendingWarpEntry(WarpPage* self)
{
    if (g_pendingWarpEntry == WARP_ENTRY_NONE) {
        return;
    }
    // The letterbox (for a shorter time in the hideout) and the level's title caption.
    SetScreenElementHoldTime(
        &g_letterboxElement,
        LEVEL_ID(g_saveData->episodeIndex, g_saveData->levelIndex) == LEVEL_THE_HIDEOUT ? 0.5f : 2.0f);
    g_letterboxElement.vt->setMode(&g_letterboxElement, SCREEN_ELEMENT_MODE_SHOWN);
    g_locationCaption.pending = 0;
    g_locationCaption.vt->setMode(&g_locationCaption, SCREEN_ELEMENT_MODE_HIDDEN);
#ifdef VERSION_EU
    SetElementWideTextToLevel(&g_locationCaption, g_saveData->episodeIndex, g_saveData->levelIndex);
#else
    SetElementTextToLevel(&g_locationCaption, g_saveData->episodeIndex, g_saveData->levelIndex);
#endif
    g_locationCaption.announcing = 1;
    SetScreenElementHoldTime(&g_locationCaption, 0.0f);
    g_locationCaption.vt->setMode(&g_locationCaption, SCREEN_ELEMENT_MODE_SHOWN);
    // Hold the entry's animation at the end the warp reached, and bring back what the close hides.
    Animation* animation = self->entries[g_pendingWarpEntry].animation;
    if (animation) {
        f32 startTime = g_pendingWarpEntryReversed ? 0.0f : animation->length;
        ReplaceAnimationPlayer(animation, self, 0, &self->entryPlayer, startTime, 0.0f);
    }
    if (self->closeAnimation) {
        for (s32 i = 0; i < self->closeAnimation->startEventCount; i++) {
            AnimEvent* event = &self->closeAnimation->startEvents[i];
            if (event->kind == ANIM_EVENT_HIDE_OBJECT) {
                BaseObject* object = FindFirstObjectById(self->world,
                                                         OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                                         event->firstArg.i, self);
                if (object) {
                    object->desc->addToParent(object);
                }
            }
        }
    }
    g_pendingWarpEntry = WARP_ENTRY_NONE;
}

// Updates the warp page by its mode. CLOSED stops the page's animations and takes it out of the world once both
// are gone, BROWSING moves the highlight to the cursor's entry and eases the marker toward it, and WARPING plays
// the warp's entry animation once. Every entry's rings, picture and highlight ease toward their targets.
void UpdateWarpPage(WarpPage* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    switch (self->mode) {
    case WARP_PAGE_CLOSED:
        if (self->pagePlayer) {
            StopAnimationPlayer(self->pagePlayer);
            self->pagePlayer = NULL;
        }
        if (self->entryPlayer) {
            StopAnimationPlayer(self->entryPlayer);
            self->entryPlayer = NULL;
        }
        if (!self->pagePlayer && !self->entryPlayer) {
            self->desc->removeFromParent(self);
        }
        break;
    case WARP_PAGE_BROWSING:
        if (self->lastCursor != self->cursor) {
            SelectWarpPageEntry(self, self->cursor);
            if (IsWarpEntryAvailable(self, self->lastCursor, NULL, NULL)) {
                self->entries[self->lastCursor].highlightOpacity = 0.0f;
            }
            if (IsWarpEntryAvailable(self, self->cursor, NULL, NULL)) {
                self->entries[self->cursor].highlightOpacity = 1.0f;
            }
            self->entries[WARP_ENTRY_HUB_GATE].highlightOpacity = self->entries[WARP_ENTRY_HUB].highlightOpacity;
            self->lastCursor = self->cursor;
        }
        Vu0::Q(self->markerPoint) = ApproachPointWithRamp(Vu0::Q(self->markerPoint),
                                                          Vu0::Q(self->markerTarget), g_gameClock.step,
                                                          &g_warpMarkerRamp.ramp, NULL);
        break;
    case WARP_PAGE_WARPING:
        if (self->lastCursor != self->cursor) {
            if (self->warpChosen == 0) {
                SelectWarpPageEntry(self, self->cursor);
                SetScreenElementHoldTime(&g_locationCaption, 0.0f);
                g_locationCaption.vt->show(&g_locationCaption);
            }
            // The destination's animation in reverse (into its picture), or, on the way out of a level
            // to the hub, that level's forwards.
            s64 cursor = self->cursor;
            s32 reverse = 0;
            if (cursor != WARP_ENTRY_HUB || self->warpChosen != 0) {
                reverse = 1;
            }
            s32 animatedEntry = reverse ? self->cursor : GetCurrentWarpEntry();
            Animation* animation = self->entries[animatedEntry].animation;
            if (g_elementStack.resumeState != ELEMENT_STACK_HIDEOUT) {
                self->entries[GetCurrentWarpEntry()].highlightOpacity = 0.0f;
                self->entries[self->cursor].highlightOpacity = 1.0f;
                self->entries[self->cursor].pictureOpacity = 1.0f;
                self->entries[WARP_ENTRY_HUB_GATE].highlightOpacity = self->entries[WARP_ENTRY_HUB].highlightOpacity;
            }
            if (animation) {
                f32 startTime = reverse ? animation->length : 0.0f;
                f32 rate = reverse ? -1.0f : 1.0f;
                ReplaceAnimationPlayer(animation, self, ANIMATION_PLAYER_FOLLOW_CURVES, &self->entryPlayer, startTime, rate);
                SetPendingWarpEntry(self, animatedEntry, reverse);
            }
            self->warpChosen = 0;
            self->lastCursor = self->cursor;
        }
        break;
    }
    if (self->mode != WARP_PAGE_CLOSED) {
        for (s32 i = 0; i < WARP_ENTRY_COUNT; i++) {
            WarpEntry* entry = &self->entries[i];
            entry->ringScale = ApproachValueWithRamp(entry->ringScale, entry->ringScaleTarget,
                                                     g_gameClock.step, &g_warpRingScaleRamp.ramp, NULL);
            entry->spinAngle = WrapAngle(entry->spinAngle + entry->spinSpeed * g_gameClock.step);
            PlacedObject* picture = entry->picture;
            PlacedObject* highlight = entry->highlight;
            if (picture) {
                picture->objectFade->level = ApproachValueWithRamp(picture->objectFade->level, entry->pictureOpacity, dt,
                    self->openKind == WARP_OPEN_FROM_MENU ? &g_warpPictureRampFromMenu.ramp : &g_warpPictureRampFromFade.ramp, NULL);
            }
            if (highlight) {
                highlight->objectFade->level = ApproachValueWithRamp(highlight->objectFade->level,
                                                                     entry->highlightOpacity, dt,
                    self->openKind == WARP_OPEN_FROM_MENU ? &g_warpPictureRampFromMenu.ramp : &g_warpPictureRampFromFade.ramp, NULL);
            }
        }
    }
}

// Draws the warp page at WARP_PAGE_FIELD_OF_VIEW whatever the camera's zoom, which is then put back.
void DrawWarpPageTree(WarpPage* self, Camera* view, FadedTransform* parent)
{
    FadedTransform transform;
    Camera* camera = g_camera;
    f32 savedFieldOfView = camera->fieldOfView;
    f32 savedFieldOfViewGoal = camera->fieldOfViewGoal;
    SnapCameraFieldOfView(camera, WARP_PAGE_FIELD_OF_VIEW);
    BuildPlacedObjectTransform(self, parent, &transform);
    BuildMatrixFromRotationAndTranslation(&view->position, &view->rotationMatrix, &transform.matrix);
    DrawPlacedObjectTree(self, view, &transform);
    SnapCameraFieldOfView(g_camera, savedFieldOfView);
    g_camera->fieldOfViewGoal = savedFieldOfViewGoal;
}

// Moves the warp page on when an animation ends (arg is its player): OPENING enters the mode the page was
// opened for, WARPING lets the screen fade start the load, and CLOSING closes the page and ends the fade.
void HandleWarpPageNotification(WarpPage* self, s32 kind, void* arg)
{
    HandlePlacedObjectNotification(self, kind, arg);
    if (kind != OBJECT_NOTIFY_ANIMATION_ENDED) {
        return;
    }
    switch (self->mode) {
    case WARP_PAGE_OPENING:
        SetWarpPageMode(self, self->openKind);
        return;
    case WARP_PAGE_WARPING:
        SetScreenFadeMode(&g_screenFade, SCREEN_FADE_MODE_LOADING);
        return;
    case WARP_PAGE_CLOSING:
        if ((AnimationPlayer*)arg != self->pagePlayer) {
            return;
        }
        if (g_screenFade.mode == SCREEN_FADE_MODE_FADING_IN) {
            SetScreenFadeMode(&g_screenFade, SCREEN_FADE_MODE_IDLE);
        }
        SetWarpPageMode(self, WARP_PAGE_CLOSED);
        return;
    }
}

// Switches the warp page's mode. OPENING and CLOSING play the page's open or close animation, and
// fall back to CLOSED without one.
void SetWarpPageMode(WarpPage* self, s32 next)
{
    if (self->mode == next) {
        return;
    }
    // Leaving the old mode.
    switch (self->mode) {
    case WARP_PAGE_OPENING:
    case WARP_PAGE_CLOSING:
        EndPlayingSound(self->sound, 0);
        break;
    case WARP_PAGE_BROWSING:
        if (self->warpChosen == 0) {
            g_locationCaption.vt->hide(&g_locationCaption);
        }
        for (s32 n = 0; n < WARP_ENTRY_COUNT; n++) {
            self->entries[n].ringScaleTarget = 0.0f;
        }
        break;
    // Leaving CLOSED: show the page, its pictures and highlights without a fade.
    case WARP_PAGE_CLOSED: {
        self->desc->addToParent(self);
        for (s32 n = 0; n < WARP_ENTRY_COUNT; n++) {
            WarpEntry* entry = &self->entries[n];
            if (IsWarpEntryAvailable(self, n, NULL, NULL)) {
                entry->pictureOpacity = 1.0f;
                s32 highlighted = self->openKind == WARP_OPEN_FROM_FADE ? GetCurrentWarpEntry() : self->cursor;
                entry->highlightOpacity = n == highlighted ? 1.0f : 0.0f;
            } else {
                entry->highlightOpacity = 0.0f;
                entry->pictureOpacity = 0.0f;
            }
        }
        self->entries[WARP_ENTRY_HUB_GATE].highlightOpacity = self->entries[WARP_ENTRY_HUB].highlightOpacity;
        for (s32 n = 0; n < WARP_ENTRY_COUNT; n++) {
            WarpEntry* entry = &self->entries[n];
            PlacedObject* picture = entry->picture;
            PlacedObject* highlight = entry->highlight;
            if (picture) {
                picture->desc->addToParent(picture);
                EnsureObjectFade(picture);
                picture->objectFade->rate = 0.0f;
                picture->objectFade->level = entry->pictureOpacity;
            }
            if (highlight) {
                highlight->desc->addToParent(highlight);
                EnsureObjectFade(highlight);
                highlight->objectFade->rate = 0.0f;
                highlight->objectFade->level = entry->highlightOpacity;
            }
        }
        break;
    }
    }
    // Entering the new mode.
    switch (next) {
    // OPENING: for a fade's warp, hold the map at the end the warp's animation starts from; from the
    // menu, show the whole map with the marker on the cursor's entry.
    case WARP_PAGE_OPENING: {
        if (self->openKind == WARP_OPEN_FROM_FADE) {
            s32 awayFromHub = self->cursor != WARP_ENTRY_HUB;
            Animation* animation = self->entries[awayFromHub ? self->cursor : GetCurrentWarpEntry()].animation;
            if (animation) {
                f32 startTime = awayFromHub ? animation->length : 0.0f;
                ReplaceAnimationPlayer(animation, self, 0, &self->entryPlayer, startTime, 0.0f);
            }
        } else {
            Animation* animation = self->entries[WARP_ENTRY_HUB].animation;
            if (animation) {
                ReplaceAnimationPlayer(animation, self, 0, &self->entryPlayer, 0.0f, 0.0f);
            }
            MoveWarpMarkerToEntry(self, self->cursor);
            self->markerPoint = self->markerTarget;
            SelectWarpPageEntry(self, self->cursor);
            SetScreenElementHoldTime(&g_locationCaption, 0.0f);
            g_locationCaption.vt->show(&g_locationCaption);
            StartSoundEffect(SOUND_EFFECT_WARP_MAP_OPEN, &self->sound, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f,
                             0.0f, NULL, NULL);
            for (s32 i = 0; i < WARP_ENTRY_COUNT; i++) {
                WarpEntry* entry = &self->entries[i];
                s32 reachable = IsWarpEntryReachable(self, i);
                entry->reachable = reachable;
                entry->greenRings = reachable
                    && ((i >= WARP_ENTRY_FIRST_KEY_LEVEL && i < WARP_ENTRY_BOSS) || i == WARP_ENTRY_INTRO);
                entry->ringScale = entry->ringScaleTarget = 0.0f;
            }
        }
        self->lastCursor = self->cursor;
        Animation* pageAnimation = self->openAnimation;
        if (pageAnimation) {
            ReplaceAnimationPlayer(pageAnimation, self, 0, &self->pagePlayer, 0.0f, 1.0f);
        } else {
            next = WARP_PAGE_CLOSED;
        }
        break;
    }
    // CLOSING: hide the caption, announce the level a warp reached and play the close animation.
    case WARP_PAGE_CLOSING: {
        if (self->warpChosen == 0) {
            g_locationCaption.vt->hide(&g_locationCaption);
            if (self->openKind == WARP_OPEN_FROM_MENU) {
                StartSoundEffect(SOUND_EFFECT_WARP_MAP_CLOSE, &self->sound, NULL, NULL, 3000.0f, 300.0f, 1.0f,
                                 0.0f, 0.0f, NULL, NULL);
            }
        }
        AnnouncePendingWarpEntry(self);
        Animation* pageAnimation = self->closeAnimation;
        if (pageAnimation) {
            ReplaceAnimationPlayer(pageAnimation, self, 0, &self->pagePlayer, 0.0f, 1.0f);
        } else {
            next = WARP_PAGE_CLOSED;
        }
        break;
    }
    // BROWSING: grow the rings of every entry but the selected one, where the marker stands.
    case WARP_PAGE_BROWSING:
        for (s32 n = 0; n < WARP_ENTRY_COUNT; n++) {
            if (n != self->selected) {
                self->entries[n].ringScaleTarget = 1.0f;
            }
        }
        break;
    case WARP_PAGE_WARPING:
        self->lastCursor = WARP_ENTRY_NONE;
        break;
    // CLOSED: take the pictures and highlights off the page.
    case WARP_PAGE_CLOSED:
        for (s32 i = 0; i < WARP_ENTRY_COUNT; i++) {
            PlacedObject* picture = self->entries[i].picture;
            PlacedObject* highlight = self->entries[i].highlight;
            if (picture) {
                if (picture->objectFade) {
                    RemoveObjectFade(picture->objectFade);
                }
                picture->desc->removeFromParent(picture);
            }
            if (highlight) {
                if (highlight->objectFade) {
                    RemoveObjectFade(highlight->objectFade);
                }
                highlight->desc->removeFromParent(highlight);
            }
        }
        break;
    }
    self->mode = next;
    self->modeTime = g_gameClock.elapsed;
}

// Moves the warp page's cursor to an entry, opening the page if it is not open. For a fade, a page
// that is already BROWSING (the player confirmed a warp on it) goes on to WARPING.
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

// Closes the warp page when the player leaves the map without a warp.
void BeginWarpPageClose(WarpPage* self)
{
    switch (self->mode) {
    case WARP_PAGE_OPENING:
    case WARP_PAGE_BROWSING:
        SetWarpPageMode(self, WARP_PAGE_CLOSING);
        break;
    }
}

// Moves the warp page's cursor one way (a WarpCursorDirection) to the next reachable entry,
// skipping the unreachable ones.
void MoveWarpCursor(WarpPage* self, s32 direction)
{
    WarpCursorMoves* moves = g_warpCursorTables[self->episode];
    if (!moves) {
        PlaySoundEffect(SOUND_EFFECT_MENU_REFUSE);
        return;
    }
    s32 next = moves[self->cursor][direction];
    while (next != WARP_ENTRY_NONE && !self->entries[next].reachable) {
        next = moves[next][direction];
    }
    if (next != WARP_ENTRY_NONE && self->entries[next].reachable) {
        SetWarpCursor(self, next, WARP_OPEN_FROM_MENU);
        PlaySoundEffect(SOUND_EFFECT_MENU_MOVE);
    } else {
        PlaySoundEffect(SOUND_EFFECT_MENU_REFUSE);
    }
}

// Sets out[0] and out[1] to the screen position (x and y in screen units) of one of an entry's two anchors, or to
// the screen's center if the entry has no such anchor.
// Bug: ProjectPointToCamera also writes the depth to out[2], for which DrawWarpMenu has no room.
void ProjectWarpEntryToScreen(WarpPage* self, s32 entry, s32 useSideAnchor, f32* out)
{
    Vec4 point;
    BaseObject* anchor = useSideAnchor ? self->entries[entry].sideAnchor : self->entries[entry].ringAnchor;
    if (anchor) {
        TransformPointBetweenFrames(anchor->parent, self, &((TransformObject*)anchor)->pos, &point);
        Camera* camera = g_camera;
        Vu0::Q(point) = Vu0::Rotate(camera->rotationMatrix, Vu0::Q(point));
        Vu0::Q(point) = Vu0::Add(Vu0::Q(camera->position), Vu0::Q(point));
        ProjectPointToCamera(camera, &point, (Vec4*)out);
        // From -1..1 (y up) to screen units (y down).
        out[0] = out[0] * SCREEN_CENTER_X + SCREEN_CENTER_X;
        out[1] = out[1] * -SCREEN_CENTER_Y + SCREEN_CENTER_Y;
    } else {
        out[0] = SCREEN_CENTER_X;
        out[1] = SCREEN_CENTER_Y;
    }
}

// Makes the entry the selected one: the marker goes to it, its rings shrink away under the marker
// and the previous selection's grow back.
void MoveWarpMarkerToEntry(WarpPage* self, s32 entry)
{
    if (self->selected == entry) {
        return;
    }
    BaseObject* anchor = self->entries[entry].ringAnchor;
    if (anchor) {
        TransformPointBetweenFrames(anchor->parent, self, &((TransformObject*)anchor)->pos, &self->markerTarget);
    } else {
        self->markerTarget = g_zeroVector;
    }
    self->entries[entry].ringScaleTarget = 0.0f;
    if (self->selected != WARP_ENTRY_NONE) {
        self->entries[self->selected].ringScaleTarget = 1.0f;
    }
    self->selected = entry;
}

// Sets up the warp menu for a level: the button hints (which PAL does not show) and no page yet.
void InitWarpMenu(WarpMenu* self)
{
    SetupScreenElementText(self);
#ifndef VERSION_EU
    if (IsFontLoaded(FONT_ID_COUNTER)) {
        self->frame = &g_warpMenuStyle;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
#endif
    SetScreenElementHoldTime(self, 0.0f);
    SetScreenElementScale(self, 0.6f);
    self->color.word = TEXT_COLOR_TRANSLUCENT;
#ifndef VERSION_EU
    self->vt->setText(self, "&2T&. : Back\n&2(&. : Move\n&2X&. : Warp");
#endif
    self->current = NULL;
    FillMemory(self->pages, 0, sizeof(self->pages));
}

// The buttons that leave the map.
#define WARP_MENU_BACK_BUTTONS (PAD_BUTTON_TRIANGLE | PAD_BUTTON_SELECT | PAD_BUTTON_START)

// Reads the pad while the warp menu's page is BROWSING: the cursor moves, and Cross warps to its entry, or only
// closes the map on the player's own.
void HandleWarpMenuInput(WarpMenu* self, PadRecord* pad)
{
    s32 episode;
    s32 level;

    if (!self->current) {
        return;
    }
    if (self->current->mode != WARP_PAGE_BROWSING) {
        return;
    }
    if (self->current->warpChosen != 0) {
        return;
    }
    // The map closes when the controller goes too.
    if ((pad->pressed & WARP_MENU_BACK_BUTTONS) != 0 || pad->connectionMode == PAD_MODE_SEARCHING) {
        PopStackElement(&g_elementStack);
        ClearPadPressedBits(&g_padRecord, WARP_MENU_BACK_BUTTONS);
        return;
    }
    // Wait until the menu is fully shown: SCREEN_ELEMENT_MODE_SHOWN is the same number as WARP_PAGE_BROWSING,
    // which is the page's mode here.
    if (self->mode != self->current->mode) {
        return;
    }

    s32 available = IsWarpEntryAvailable(self->current, self->current->cursor, &episode, &level);
    s32 stepX = GetPadHorizontalStep(pad);
    s32 stepY = GetPadVerticalStep(pad);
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
                const DiscFileKey* levelKey = GetLevelFileKey(LEVEL_ID(episode, level));
                self->current->warpChosen = 1;
                PopStackElement(&g_elementStack);
                StartLevelFade(levelKey, OBJECT_ID_NONE, SCREEN_FADE_STYLE_MAP);
            } else {
                PlaySoundEffect(SOUND_EFFECT_MENU_REFUSE);
            }
        } else {
            PopStackElement(&g_elementStack);
        }
    }

    if (available != 0) {
        self->cursorScaleTarget = 1.0f;
    } else {
        self->cursorScaleTarget = g_warpMenuUnavailableScale;
    }
    self->cursorScale = ApproachValueWithRamp(self->cursorScale, self->cursorScaleTarget, g_gameClock.step,
                                              &g_warpPictureRampFromMenu.ramp, NULL);
}

// Opens or closes the warp menu as it becomes the top of the element stack or stops being so.
// Opening puts the cursor on the player's level (from the hideout, on the hub, or on the intro level
// while the hub has not been entered) and stops the game clock; closing resumes play, unless a warp
// was chosen. The level music of A Deadly Dance, which its fight follows, pauses meanwhile.
void SetWarpMenuOpen(WarpMenu* self, s32 open)
{
    if (!open == !self->open) {
        return;
    }
    if (open != 0) {
        HideScreenElements();
        s32 entry = GetCurrentWarpEntry();
        if (entry == WARP_ENTRY_HIDEOUT) {
            entry = IsWarpEntryAvailable(self->current, WARP_ENTRY_HUB, NULL, NULL) ? WARP_ENTRY_HUB : WARP_ENTRY_INTRO;
        }
        SetWarpCursor(self->current, entry, WARP_OPEN_FROM_MENU);
        self->cursorScaleTarget = 1.0f;
        self->cursorScale = 1.0f;
        Animation* animation = self->current->openAnimation;
        if (animation) {
            SetScreenElementSlideInTime(self, animation->length);
        }
        if (LEVEL_ID(g_saveData->episodeIndex, g_saveData->levelIndex) == LEVEL_A_DEADLY_DANCE) {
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
            if (animation) {
                SetScreenElementSlideOutTime(self, animation->length);
            }
            ClearPadSelectFlags(PAD_SELECT_MENU);
            SetElementStackState(&g_elementStack, ELEMENT_STACK_PLAY);
            if (LEVEL_ID(g_saveData->episodeIndex, g_saveData->levelIndex) == LEVEL_A_DEADLY_DANCE) {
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

// Draws a filled circle as a triangle fan from `angle` on, shaded from a color at the center to one
// on the rim; flags are CircleFlag bits.
void DrawColoredCircle(f32 centerX, f32 centerY, f32 radius, f32 angle, s32 segments, const u32* centerColor,
                       const u32* rimColor, s32 flags)
{
    Rgba clearColor;
    f32 rim[2];
    f32 step = TWO_PI / (f32)segments;
    // Color only, whatever the depth: the alpha test never passes but still writes the frame.
    BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1,
                        GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_FRAME_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    AddGifRegisterWrite(&g_gsPacketWriter, GS_ALPHA_1,
                        (flags & CIRCLE_ADDITIVE)
                            ? GS_ALPHA(GS_BLEND_SOURCE, GS_BLEND_ZERO, GS_BLEND_SOURCE, GS_BLEND_DEST)
                            : GS_ALPHA_NORMAL);
    // The fan: the center, then the rim's points, the last of which closes it.
    BeginGifTag(&g_gsPacketWriter, GS_PRIM_TRIANGLE_FAN | GS_PRIM_GOURAUD | GS_PRIM_BLEND, 2,
                GIF_REGS2(GIF_REG_RGBAQ, GIF_REG_XYZF2));
    AddGifRgbaEntry(&g_gsPacketWriter, *centerColor);
    AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(centerX), ScreenToGs::Y(centerY), 0, 0);
    clearColor.word = 0;
    for (s32 i = 0; i < segments + 1; i++) {
        ComputeSinCos(WrapAngle(angle), &rim[0], &rim[1]);
        rim[0] = rim[0] * radius + centerX;
        rim[1] = rim[1] * radius + centerY;
        if ((i & 1) && (flags & CIRCLE_CLEAR_ALTERNATE_RIM)) {
            AddGifRgbaEntry(&g_gsPacketWriter, clearColor.word);
        } else {
            AddGifRgbaEntry(&g_gsPacketWriter, *rimColor);
        }
        angle += step;
        AddGifXyzfEntry(&g_gsPacketWriter, ScreenToGs::X(rim[0]), ScreenToGs::Y(rim[1]), 0, 0);
    }
}

// The icon font's glyphs of a level's treasure key, found and not found yet.
#define KEY_FOUND_GLYPH "k"
#define KEY_MISSING_GLYPH "l"

// Draws the marker on the selected entry, then two counter-spinning rings on each reachable entry and a key icon
// on the levels that have a treasure key.
void DrawWarpMenu(WarpMenu* self)
{
    if (!self->current) {
        return;
    }
    // Drawn at a field of view of 1, about as the page itself is (WARP_PAGE_FIELD_OF_VIEW).
    Camera* camera = g_camera;
    f32 savedFieldOfView = camera->fieldOfView;
    f32 savedFieldOfViewGoal = camera->fieldOfViewGoal;
    SnapCameraFieldOfView(camera, 1.0f);
    // The marker: a dark spinning shadow under Sly's pulsing raccoon logo.
    if (g_raccoonLogo) {
        Vec4 point;
        f32 center[2];
        GsColor shadowColor;
        GsColor shadowRimColor;
        f32 fade = self->blend * self->blend;
        point = self->current->markerPoint;
        Camera* view = g_camera;
        Vu0::Q(point) = Vu0::Rotate(view->rotationMatrix, Vu0::Q(point));
        Vu0::Q(point) = Vu0::Add(Vu0::Q(view->position), Vu0::Q(point));
        // Bug: the depth it also writes goes past the end of center.
        ProjectPointToCamera(view, &point, (Vec4*)center);
        center[0] = center[0] * SCREEN_CENTER_X + SCREEN_CENTER_X;
        center[1] = center[1] * -SCREEN_CENTER_Y + SCREEN_CENTER_Y;
        shadowColor.r = 0;
        shadowColor.g = 0;
        shadowColor.b = 0;
        shadowColor.a = (u8)(s32)(fade * 145.0f);
        shadowRimColor.r = 0;
        shadowRimColor.g = 0;
        shadowRimColor.b = 0;
        shadowRimColor.a = 0;
        DrawColoredCircle(center[0], center[1], 40.0f, WrapAngle(g_gameClock.elapsed), 12, &shadowColor.word,
                          &shadowRimColor.word, CIRCLE_CLEAR_ALTERNATE_RIM);
        f32 pulse = Sine(g_gameClock.elapsed * 10.0f);
        DrawRaccoonLogo(g_raccoonLogo, center[0], center[1], pulse * 0.2f + 1.0f, fade);
    }
    for (s32 i = 0; i < WARP_ENTRY_COUNT; i++) {
        WarpEntry* entry = &self->current->entries[i];
        if (!entry->reachable) {
            continue;
        }
        GsColor centerColor, rimColor, unusedColor;
        if (entry->greenRings) {
            centerColor = GsColor(0x9F, 0xFF, 0xE8, 0x4B);
            rimColor = GsColor(0x5C, 0xFF, 0xB6, 0);
            unusedColor = GsColor(0x19, 0xFF, 0x64, 0);
        } else {
            centerColor = GsColor(0xE8, 0xE8, 0xE8, 0x4B);
            rimColor = GsColor(0xB6, 0xB6, 0xB6, 0);
            unusedColor = GsColor(0x4B, 0x4B, 0x4B, 0);
        }
        f32 pos[2];
        ProjectWarpEntryToScreen(self->current, i, 0, pos);
        f32 size = entry->ringScale * self->blend;
        // Full-size rings of a key level whose key is not found yet pulse.
        if (AreFloatsNearlyEqual(size, 1.0f, 0.0001f) && i < WARP_ENTRY_LEVEL_COUNT) {
            s32 episode = self->current->episode;
            if ((GetLevelGoals(LEVEL_ID(episode, i)) & LEVEL_FLAG_KEY)
                && !(g_saveData->episodes[episode].levels[i].flags & LEVEL_FLAG_KEY)) {
                size = Sine(g_gameClock.elapsed * 20.0f) * 0.2f + 0.8f;
            }
        }
        Rgba colorA = centerColor;
        Rgba colorB = rimColor;
        DrawColoredCircle(pos[0], pos[1], size * g_warpRingRadius, entry->spinAngle, 14, &colorA.word,
                          &colorB.word, CIRCLE_ADDITIVE | CIRCLE_CLEAR_ALTERNATE_RIM);
        colorB = centerColor;
        colorA = rimColor;
        DrawColoredCircle(pos[0], pos[1], size * g_warpInnerRingRadius, -entry->spinAngle, 10, &colorB.word,
                          &colorA.word, CIRCLE_ADDITIVE | CIRCLE_CLEAR_ALTERNATE_RIM);
        if (i < WARP_ENTRY_LEVEL_COUNT) {
            s32 episode = self->current->episode;
            if (GetLevelGoals(LEVEL_ID(episode, i)) & LEVEL_FLAG_KEY) {
                f32 ringScale = entry->ringScale;
                s32 levelFlags = g_saveData->episodes[episode].levels[i].flags;
                Font* font = GetFontById(FONT_ID_EPISODE_ICONS);
                f32 fontScale = g_warpKeyIconScale * ringScale;
                PushFontScale(font, fontScale, fontScale);
                f32 x = pos[0];
                f32 y = pos[1];
                colorB = self->color;
                colorB.a = 0xFF;
                MenuLayout layout(x, y, 0.0f, 0.0f, colorB.word, TEXT_ALIGN_CENTER, TEXT_ALIGN_CENTER);
                DrawFontString(font, (levelFlags & LEVEL_FLAG_KEY) ? KEY_FOUND_GLYPH : KEY_MISSING_GLYPH,
                               &layout, NULL, &g_gsPacketWriter);
                PopFontScale(font);
            }
        }
    }
    SnapCameraFieldOfView(g_camera, savedFieldOfView);
    g_camera->fieldOfViewGoal = savedFieldOfViewGoal;
}
