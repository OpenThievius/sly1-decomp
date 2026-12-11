// SPDX-License-Identifier: CC0-1.0
// The 0x40-byte record at g_screenFade (.data) and the 0x14-byte request it holds twice.
// Written for this project from what retail's code does (matching/build/swarm/st3/groups.tsv, g3602
// and g3641).
//
// g_screenFade is not an object of class 0x67 (0x570 bytes): its label is a word, the next one
// (g_screenFadeMode, its mode) runs to g_warpMenuUnavailableScale, and every reader stays inside those 0x40
// bytes. screen_fade.cpp defines it whole, as zeros, with its functions: ResetScreenFade,
// UpdateScreenFade, DrawScreenFade, StartScreenFade, SetFadeSkipRequest, StartFadeSkip and
// SetScreenFadeMode.
//
// The fade between levels: the screen fades out (opacity 0 to 1 over the time since
// modeStartTime), the level of the request is loaded, and it fades back in. The skip request is
// a second one a scene stores (placed-object message 26) and Start carries out while the player
// has no control [inference: the skip of an in-engine scene or a watched movie]. The opening
// before the title screen stores none: Start there is the entry queue's skip (ControlPlayer).
#ifndef SCREEN_FADE_H
#define SCREEN_FADE_H

#include "common.h"
#include "identity_key.h"

// The flags of a level load (FadeRequest::flags, WorldLoadRequest::flags; EnterLevel and
// RunPendingWorldLoad act on them).
enum WorldLoadFlag {
    WORLD_LOAD_FLAG_RESTORE_CHECKPOINT = 0x1,   // the flag table of the last checkpoint is restored
    WORLD_LOAD_FLAG_RESET_LIVES = 0x2,          // lives and charms are reset (as after a game over)
    WORLD_LOAD_FLAG_NEW_SESSION = 0x4,          // the whole session is reset (leaving to the title)
    WORLD_LOAD_FLAG_SAME_LEVEL = 0x8,           // the level just played is loaded again (StartScreenFade sets it)
    WORLD_LOAD_FLAG_SHOW_LIVES = 0x10,          // the lives counter is shown once the level is in
};

// ScreenFade::mode, by SetScreenFadeMode.
enum ScreenFadeMode {
    SCREEN_FADE_MODE_RESET = -1,        // ResetScreenFade only: makes the switch to IDLE act
    SCREEN_FADE_MODE_IDLE = 0,
    SCREEN_FADE_MODE_FADING_OUT = 1,
    SCREEN_FADE_MODE_LOADING = 2,       // the request's level is loaded (QueueWorldLoad) and awaited
    SCREEN_FADE_MODE_FADING_IN = 3,
};

// ScreenFade::style: how the screen fades.
enum ScreenFadeStyle {
    SCREEN_FADE_STYLE_QUICK = 0,        // black, 0.5 s out and 0.25 s in
    SCREEN_FADE_STYLE_SLOW = 1,         // 1.5 s out and 1 s in, drawn with g_coloredTriangleSet when there is one
    SCREEN_FADE_STYLE_MAP = 2,          // the warp page's map is shown over the load instead of black
    SCREEN_FADE_STYLE_CUT = 3,          // no fade out: the load starts at once
};

// FadeRequest::kind.
enum FadeRequestKind {
    FADE_REQUEST_KIND_NONE = 0,
    FADE_REQUEST_KIND_LOAD_LEVEL = 1,   // the only kind any sender stores
};

// A level load the fade carries out: StartScreenFade copies one into the record from its
// callers' stacks; StartFadeSkip copies the skip request over the active one as 0x14 bytes
// (FadeRequestBlock: two unaligned doublewords and a word).
struct FadeRequest {
    s32 kind;               // 0x00: FadeRequestKind
    union {
        IdentityKey* key;   // 0x04: the level to load; StartScreenFade and StartFadeSkip compare it with g_loadedLevelKey
        u8* text;           // 0x04: the same key, as some callers spell it
    };
    s32 arrivalKeyA;        // 0x08: where the player arrives in the level loaded, -1 for none (FindArrivalPoint);
    s32 arrivalKeyB;        // 0x0C: SetScreenFadeMode hands both to QueueWorldLoad (WorldLoadRequest)
    s32 flags;              // 0x10: WorldLoadFlag bits; StartScreenFade and StartFadeSkip set WORLD_LOAD_FLAG_SAME_LEVEL when there is no key or it is g_loadedLevelKey
};

struct ScreenFade {
    s32 f00;                // 0x00: read or written by nothing
    s32 mode;               // 0x04: ScreenFadeMode (g_screenFadeMode)
    f32 modeStartTime;      // 0x08: the clock when mode was set
    union {
        f32 opacity;        // 0x0C: 0 clear to 1 black
        s32 opacityWord;    // 0x0C: SetScreenFadeMode clears it as a word
    };
    FadeRequest active;     // 0x10: the load under way
    s32 style;              // 0x24: ScreenFadeStyle
    FadeRequest skipRequest; // 0x28: the load Start skips to (SetFadeSkipRequest, StartFadeSkip)
    s32 skipStyle;          // 0x3C: its style
};

typedef char check_FadeRequest[sizeof(FadeRequest) == 0x14 ? 1 : -1];
typedef char check_ScreenFade[sizeof(ScreenFade) == 0x40 ? 1 : -1];

extern ScreenFade g_screenFade;

#endif
