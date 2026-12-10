// SPDX-License-Identifier: CC0-1.0
// Class 0x67 (descriptor g_warpPageClass, 0x570 bytes), a placed object: a warp page, a screen of
// eleven entries with a cursor moved between them (MoveWarpCursor) and a mode that opens,
// shows and closes it (SetWarpPageMode). Written for this project from what retail's code does
// (matching/config/us/classes.tsv).
//
// Its fields follow class 0x02's and end at the size its descriptor gives; the pads keep every
// field at its retail offset.
#ifndef WARP_PAGE_H
#define WARP_PAGE_H

#include "placed_object.h"
#include "shapes.h"

struct PlayingSound;    // playing_sound.h
struct AnimationPlayer;
struct Camera;

// The page's entries: 0 to 8 are the episode's levels by level index, then two special ones.
enum WarpEntryIndex {
    WARP_ENTRY_HUB = 1,         // the episode's hub level [inference]; it opens the first levels
    WARP_ENTRY_LEVEL_COUNT = 9, // entries below this are levels of the page's episode
    WARP_ENTRY_BOSS = 9,        // shown once an episode flag of the slot's mask is set [inference: the boss]
    WARP_ENTRY_HIDEOUT = 10,    // the hideout (episode 0), always available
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

// WarpPage::openKind: who opened the page.
enum WarpPageOpenKind {
    WARP_OPEN_FROM_MENU = 2,    // the player, from the pause menu (SetWarpMenuOpen)
    WARP_OPEN_FROM_FADE = 3,    // a map-style screen fade, to show the warp (SetScreenFadeMode)
};

// One of the page's eleven entries; PostLoadWarpPage clears two values and draws a phase and a
// speed at random from a range.
struct WarpEntry {
    Animation* animation;   // 0x00: the animation SetWarpPageMode plays when the page opens on it
    PlacedObject* availableObject; // 0x04: an object SetWarpPageMode starts with weight f08
    f32 availableLevel;     // 0x08
    PlacedObject* cursorObject; // 0x0C: another, with weight f10
    f32 cursorLevel;        // 0x10
    s32 firstAnchor;        // 0x14: the anchor object used when flag is 0
    s32 secondAnchor;       // 0x18: the anchor object used when flag is nonzero
    s32 reachable;          // 0x1C: IsWarpEntryReachable's answer; MoveWarpCursor skips the entry while it is 0
    s32 brightColors;       // 0x20
    f32 dim;                // 0x24
    f32 dimTarget;          // 0x28
    f32 phase;              // 0x2C: 0 to 2 pi at random
    f32 speed;              // 0x30: 0.5 to 0.7 at random
};

// 0x67: HandleWarpPageNotification reacts to a message by mode (1, 3 or 4), StartWarpPage enters
// the page in the table of the pages (slot by id), PostLoadWarpPage sets up the entries.
struct WarpPage : PlacedObject {
    s32 mode;               // 0x2D0
    f32 modeTime;           // 0x2D4: the clock when SetWarpPageMode last entered a mode
    s32 lastCursor;         // 0x2D8: SetWarpPageMode (cursor, or -1)
    s32 cursor;             // 0x2DC: the entry under the cursor
    s32 openKind;           // 0x2E0
    Animation* openAnimation; // 0x2E4: the animation of the page opening (SetWarpPageMode)
    Animation* closeAnimation; // 0x2E8: the one of it closing; its start events of kind 10 name objects AnnouncePendingWarpEntry restarts
    AnimationPlayer* closePlayer; // 0x2EC: the player ReplaceAnimationPlayer starts
    AnimationPlayer* entryPlayer; // 0x2F0: its address goes to ReplaceAnimationPlayer (SetWarpPageMode)
    s32 slot;               // 0x2F4: 1..5 by id, else the value in the global block at +0x19D8
    WarpEntry entries[WARP_ENTRY_COUNT]; // 0x2F8
    s32 selected;           // 0x534: the selected entry (-1 for none, SetWarpPageSelectedEntry)
    u8 pad538[0x540 - 0x538];
    Vec4 smoothPoint;       // 0x540: the marker's point, eased towards targetPoint
    Vec4 targetPoint;       // 0x550: the selected entry's first anchor in the page's frame
    s32 warpChosen;         // 0x560: set once the player has confirmed a warp
    PlayingSound* sound;    // 0x564: the page's sound (StartSoundEffect, StopSoundRecord)
    u8 pad568[0x570 - 0x568];
};

typedef char check_WarpPage[sizeof(WarpPage) == 0x570 ? 1 : -1];

// The warp page on view, or none: warp_menu.cpp changes its mode and cursor. No C defines it.
extern WarpPage* g_currentWarpPage;

// The methods (matching/config/us/classes.tsv); a slot's function takes its class's object.
void HandleWarpPageNotification(WarpPage* self, s32 kind, void* msg);  // 0x67 slot 13
void PostLoadWarpPage(WarpPage* self);                                 // 0x67 slot 15
void StartWarpPage(WarpPage* self);                                    // 0x67 slot 16
void ApplyWarpPageTransform(WarpPage* self, Camera* cam, void* xf);    // 0x67 slot 36

#endif
