// SPDX-License-Identifier: CC0-1.0
// The fade from one level to the next (g_screenFade): the screen fades out, the level is loaded and the
// screen fades back in. A scene can leave it a second request, which START carries out while the player
// has no control: the level to skip to.
#ifndef SCREEN_FADE_H
#define SCREEN_FADE_H

#include "common.h"
#include "disc_file_key.h"
#include "object_finder.h"
#include "functions/screen_fade.h"
#include "functions/world_load.h"

// The flags of a level load.
enum WorldLoadFlag {
    WORLD_LOAD_FLAG_RESTORE_CHECKPOINT = 0x1,   // return to the last checkpoint
    WORLD_LOAD_FLAG_RESET_LIVES = 0x2,          // new lives and no charms, as after a game over
    WORLD_LOAD_FLAG_NEW_SESSION = 0x4,          // start over from the title screen
    WORLD_LOAD_FLAG_SAME_LEVEL = 0x8,           // it is the level just played
    WORLD_LOAD_FLAG_SHOW_LIVES = 0x10           // show the lives counter once the level is in
};

// What the fade is doing (SetScreenFadeMode).
enum ScreenFadeMode {
    SCREEN_FADE_MODE_RESET = -1,        // before its first mode
    SCREEN_FADE_MODE_IDLE = 0,
    SCREEN_FADE_MODE_FADING_OUT = 1,
    SCREEN_FADE_MODE_LOADING = 2,
    SCREEN_FADE_MODE_FADING_IN = 3
};

// How the screen fades.
enum ScreenFadeStyle {
    SCREEN_FADE_STYLE_QUICK = 0,        // black, 0.5 s out and 0.25 s in
    SCREEN_FADE_STYLE_SLOW = 1,         // 1.5 s out and 1 s in, wiping through the raccoon logo when there is one
    SCREEN_FADE_STYLE_MAP = 2,          // the map stays on the screen
    SCREEN_FADE_STYLE_CUT = 3           // straight to the load; after it a quick fade to black and in again
};

enum FadeRequestKind {
    FADE_REQUEST_KIND_NONE = 0,
    FADE_REQUEST_KIND_LOAD_LEVEL = 1
};

// A level to load.
struct FadeRequest {
    s32 kind;                   // a FadeRequestKind
    const DiscFileKey* key;     // the level, null for the one being played
    s32 arrivalPointId;         // where the player arrives (FindArrivalPoint), -1 for the level's start
    s32 arrivalScopeId;         // the object the arrival point is looked for under, -1 for none
    s32 flags;                  // WorldLoadFlag bits
};

struct ScreenFade {
    u8 reserved[4];
    s32 mode;                   // a ScreenFadeMode
    f32 modeStartTime;          // the clock when the mode was set
    f32 opacity;                // 0 clear to 1 covered
    FadeRequest active;         // the load under way
    s32 style;                  // a ScreenFadeStyle
    FadeRequest skipRequest;    // the load START skips to (SetFadeSkipRequest)
    s32 skipStyle;              // its style
};

typedef char check_FadeRequest[sizeof(FadeRequest) == 0x14 ? 1 : -1];
typedef char check_ScreenFade[sizeof(ScreenFade) == 0x40 ? 1 : -1];

// Fills in a request but for its flags.
static inline void SetLevelLoadRequest(FadeRequest* request, const DiscFileKey* key, s32 arrivalPointId, s32 arrivalScopeId)
{
    request->kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    request->key = key;
    request->arrivalPointId = arrivalPointId;
    request->arrivalScopeId = arrivalScopeId;
}

// Loads the current level again from its start, behind a fade in a style; with showLives the lives counter shows once
// it is in.
static inline void ReloadLevelWithFade(s32 showLives, s32 fadeStyle)
{
    FadeRequest request;
    SetLevelLoadRequest(&request, &g_worldLoadRequest.current, OBJECT_ID_NONE, OBJECT_ID_NONE);
    request.flags = showLives ? WORLD_LOAD_FLAG_SHOW_LIVES : 0;
    StartScreenFade(&g_screenFade, &request, fadeStyle);
}

#endif
