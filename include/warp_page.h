// SPDX-License-Identifier: CC0-1.0
// A page of the warp map (WarpPage, class CLASS_WARP_PAGE): the map of one episode, a placed object
// whose pictures of the episode's levels stand on a board in front of the camera. A cursor moves
// between its eleven entries (MoveWarpCursor), and its mode opens, shows and closes it
// (SetWarpPageMode). The warp menu (WarpMenu), a screen element, shows one page at a time.
#ifndef WARP_PAGE_H
#define WARP_PAGE_H

#include "game_progress.h"     // EPISODE_COUNT
#include "placed_object.h"
#include "screen_element.h"

struct PlayingSound;    // playing_sound.h
struct AnimationPlayer;
struct Camera;

// The page's entries: 0 to 8 are the episode's levels by level index (0 its intro, 1 its hub, 8 its
// boss level, the others its key levels; g_levelDefinitions), then two special ones.
enum WarpEntryIndex {
    WARP_ENTRY_NONE = -1,
    WARP_ENTRY_INTRO = 0,       // the episode's intro level (LEVEL_INDEX_INTRO)
    WARP_ENTRY_HUB = 1,         // the episode's hub level (LEVEL_INDEX_HUB); it opens the first key levels
    WARP_ENTRY_FIRST_KEY_LEVEL = 2, // the key levels run from here to the boss level
    WARP_ENTRY_LAST_KEY_LEVEL = 7,
    WARP_ENTRY_BOSS = 8,        // the episode's boss level
    WARP_ENTRY_LEVEL_COUNT = 9, // entries below this are levels of the page's episode
    // The far side of the hub's key gate, which is no level: available once the hub is visited and
    // the gate's lock is open (g_warpHubGateFlags). It opens the key levels behind the gate to the
    // cursor (IsWarpEntryReachable), is never a cursor stop itself and is highlighted with the hub.
    WARP_ENTRY_HUB_GATE = 9,
    WARP_ENTRY_HIDEOUT = 10,    // the hideout, always available
    WARP_ENTRY_COUNT = 11,
};

// The ways the cursor moves on the map (MoveWarpCursor).
enum WarpCursorDirection {
    WARP_CURSOR_UP = 0,
    WARP_CURSOR_DOWN = 1,
    WARP_CURSOR_LEFT = 2,
    WARP_CURSOR_RIGHT = 3,
    WARP_CURSOR_DIRECTION_COUNT
};

// The entry the cursor moves to from one entry, by WarpCursorDirection (WARP_ENTRY_NONE for none).
typedef s32 WarpCursorMoves[WARP_CURSOR_DIRECTION_COUNT];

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
    WARP_OPEN_FROM_MENU = WARP_PAGE_BROWSING,   // the player, from Select or the pause menu (SetWarpMenuOpen)
    WARP_OPEN_FROM_FADE = WARP_PAGE_WARPING,    // a map-style screen fade, to show the warp (SetScreenFadeMode)
};

// One of the page's eleven entries.
struct WarpEntry {
    // Moves the map between the entry's close-up (time 0) and the hub's (its end): played backwards
    // to warp to the entry, forwards from the level being left to warp to the hub (UpdateWarpPage),
    // and held at one end while the page opens or closes for a fade.
    Animation* animation;
    PlacedObject* picture;  // the level's picture on the map
    f32 pictureOpacity;     // what the picture fades to: 1 while the entry is available
                            // (IsWarpEntryAvailable), else 0
    PlacedObject* highlight; // the picture's highlighted copy, over it
    f32 highlightOpacity;   // what it fades to: 1 while the cursor (or the level being played) is on the entry
    BaseObject* ringAnchor; // the point the entry's rings and the marker stand at
    BaseObject* sideAnchor; // a point on the picture's other side; unused
    s32 reachable;          // whether the cursor may stop here (IsWarpEntryReachable)
    s32 greenRings;         // green rings (an episode's intro and key levels) rather than gray
    f32 ringScale;          // the size of the entry's rings (and key icon), eased to ringScaleTarget
    f32 ringScaleTarget;    // 1 while browsing, 0 for the selected entry (the marker stands there) and
                            // outside browsing
    f32 spinAngle;          // the rings' angle, 0 to 2 pi at random at first
    f32 spinSpeed;          // radians a second, 0.5 to 0.7 at random
};

struct WarpPage : PlacedObject {
    s32 mode;               // a WarpPageMode
    f32 modeTime;           // when the mode was entered; unused
    s32 lastCursor;         // the cursor UpdateWarpPage last acted on (WARP_ENTRY_NONE when WARPING starts)
    s32 cursor;             // the entry under the cursor
    s32 openKind;           // a WarpPageOpenKind
    Animation* openAnimation; // brings the map in
    Animation* closeAnimation; // and takes it away
    AnimationPlayer* pagePlayer; // plays the page's open or close animation
    AnimationPlayer* entryPlayer; // plays or holds an entry's animation
    s32 episode;            // the page's episode, 1 to 5
    WarpEntry entries[WARP_ENTRY_COUNT];
    s32 selected;           // the entry the marker goes to (WARP_ENTRY_NONE for none, MoveWarpMarkerToEntry)
    Vec4 markerPoint;       // the marker's point in the page's frame, eased toward markerTarget
    Vec4 markerTarget;      // the selected entry's ring anchor
    s32 warpChosen;         // set once the player has confirmed a warp
    PlayingSound* sound;    // the open or close sound
};

typedef char check_WarpPage[sizeof(WarpPage) == 0x570 ? 1 : -1];

// The warp menu (g_warpMenu): the map screen, which shows one warp page at a time.
struct WarpMenu : ScreenElement {
    WarpPage* current;          // the page on view, null for none
    WarpPage* pages[EPISODE_COUNT]; // the level's warp pages by episode (StartWarpPage enters them)
    f32 cursorScale;            // eased toward cursorScaleTarget; unused
    f32 cursorScaleTarget;      // 1, or g_warpMenuUnavailableScale over an entry that cannot be warped to
};

#endif
