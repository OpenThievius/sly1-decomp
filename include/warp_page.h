// SPDX-License-Identifier: CC0-1.0
// WarpPage (descriptor g_warpPageClass, 0x570 bytes), a placed object: a warp page, a screen of
// eleven entries with a cursor moved between them (MoveWarpCursor) and a mode that opens, shows and
// closes it (SetWarpPageMode).
//
// Its fields follow PlacedObject's and end at the size its descriptor gives; the pads keep every
// field at its offset.
#ifndef WARP_PAGE_H
#define WARP_PAGE_H

#include "placed_object.h"

struct PlayingSound;    // playing_sound.h
struct AnimationPlayer;
struct Camera;

// The page's entries: 0 to 8 are the episode's levels by level index (0 its intro, 1 its hub, 8 its
// boss level, the others its key levels; g_levelDefinitions), then two special ones.
enum WarpEntryIndex {
    WARP_ENTRY_INTRO = 0,       // the episode's intro level (LEVEL_INDEX_INTRO)
    WARP_ENTRY_HUB = 1,         // the episode's hub level (LEVEL_INDEX_HUB); it opens the first key levels
    WARP_ENTRY_FIRST_KEY_LEVEL = 2, // the key levels run from here to the boss level
    WARP_ENTRY_BOSS = 8,        // the episode's boss level
    WARP_ENTRY_LEVEL_COUNT = 9, // entries below this are levels of the page's episode
    // No level: available once the hub is visited and the episode has the flag g_warpHubGateFlags
    // gives for the slot (a key lock sets its episode flag when all its keys are found,
    // player.cpp), it opens the later key levels to the cursor (IsWarpEntryReachable), is never a
    // cursor stop and takes the hub's cursor mark [inference: the far side of the hub's key gate;
    // the levels it opens, 6 and 7 of episode 1 and 5 to 7 of episodes 2 to 4, are the ones players
    // reach in each hub's second section, behind the gate the first keys open].
    WARP_ENTRY_HUB_GATE = 9,
    WARP_ENTRY_HIDEOUT = 10,    // the hideout (episode 0's level 4), always available
    WARP_ENTRY_COUNT = 11,
};

// WarpPage::mode (SetWarpPageMode).
enum WarpPageMode {
    WARP_PAGE_CLOSED = 0,
    WARP_PAGE_OPENING = 1,      // the open animation plays
    WARP_PAGE_BROWSING = 2,     // the player moves the cursor
    WARP_PAGE_WARPING = 3,      // the chosen entry's animation plays, then the load starts
    WARP_PAGE_CLOSING = 4,      // the close animation plays
};

// WarpPage::openKind: who opened the page. Each value is also the mode the page enters once its
// open animation ends (HandleWarpPageNotification passes openKind to SetWarpPageMode).
enum WarpPageOpenKind {
    WARP_OPEN_FROM_MENU = 2,    // the player, from Select or the pause menu (SetWarpMenuOpen): then BROWSING
    WARP_OPEN_FROM_FADE = 3,    // a map-style screen fade, to show the warp (SetScreenFadeMode): then WARPING
};

// One of the page's eleven entries; PostLoadWarpPage clears its ring scales and draws a phase and a
// speed at random from a range.
struct WarpEntry {
    // moves the page's view between the entry (time 0) and the hub (its end) [inference]:
    // played backwards to warp to the entry, forwards from the level being left to warp to the hub
    // (UpdateWarpPage), and held at one end while the page opens or closes for a fade
    Animation* animation;
    PlacedObject* availableObject; // a mark whose ramp level eases to availableLevel
    f32 availableLevel;     // 1 while the entry is available (IsWarpEntryAvailable), else 0
    PlacedObject* cursorObject; // a mark whose ramp level eases to cursorLevel
    f32 cursorLevel;        // 1 while the cursor (or the level being played) is on the entry
    BaseObject* firstAnchor; // the object whose point the entry is drawn and selected at
    BaseObject* secondAnchor; // another, which ProjectWarpEntryToScreen takes when asked (no caller does)
    s32 reachable;          // IsWarpEntryReachable's answer; MoveWarpCursor skips the entry while it is 0, DrawWarpMenu draws only these
    s32 brightColors;       // green rings (entries 0 and 2 to 7, an episode's intro and key levels) rather than gray
    f32 ringScale;          // the size of the entry's rings (and key glyph), eased to ringScaleTarget
    f32 ringScaleTarget;    // 1 while browsing, 0 for the selected entry (the marker stands there) and outside browsing
    f32 phase;              // the rings' spin angle, 0 to 2 pi at random
    f32 speed;              // its speed, 0.5 to 0.7 at random
};

// 0x67: HandleWarpPageNotification reacts to a message by mode (1, 3 or 4), StartWarpPage enters
// the page in the table of the pages (slot by id), PostLoadWarpPage sets up the entries.
struct WarpPage : PlacedObject {
    s32 mode;
    f32 modeTime;           // the clock when SetWarpPageMode last entered a mode; never read
    s32 lastCursor;         // the cursor UpdateWarpPage last acted on (-1 when WARPING starts)
    s32 cursor;             // the entry under the cursor
    s32 openKind;           // a WarpPageOpenKind
    Animation* openAnimation; // the animation of the page opening (SetWarpPageMode)
    Animation* closeAnimation; // the one of it closing; its start events of kind 10 name objects AnnouncePendingWarpEntry restarts
    AnimationPlayer* closePlayer; // the player ReplaceAnimationPlayer starts
    AnimationPlayer* entryPlayer; // its address goes to ReplaceAnimationPlayer (SetWarpPageMode)
    s32 slot;               // the page's episode: 1..5 by id (0x1C6..0x1CA, StartWarpPage; the hideout's five
                            // pages need these ids), else GameProgress::episodeIndex
    WarpEntry entries[WARP_ENTRY_COUNT];
    s32 selected;           // the selected entry (-1 for none, SetWarpPageSelectedEntry)
    Vec4 smoothPoint;       // the marker's point, eased towards targetPoint
    Vec4 targetPoint;       // the selected entry's first anchor in the page's frame
    s32 warpChosen;         // set once the player has confirmed a warp
    PlayingSound* sound;    // the page's sound (StartSoundEffect, StopSoundRecord)
};

typedef char check_WarpPage[sizeof(WarpPage) == 0x570 ? 1 : -1];

// The warp page on view, or none: a label at g_mapScreenList.current (WarpPageList::current)
// that screen_fade.cpp, group_marker.cpp, player.cpp and pause_menu.cpp read; no C defines it.

#endif
