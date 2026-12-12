// SPDX-License-Identifier: CC0-1.0
// The file from 0x1EFCE8 to 0x1F0468 (its .data from 0x275F80, g_screenFade): the screen fade (its
// reset, update, draw, start, skip and modes) and StartLevelFade, which starts one. The range
// 0x1E88D0 to 0x1F2758 has one static initializer, warp_menu.cpp's at its end, and retail shows no
// padding or other file edge inside it, so it could have been one file; it is cut by role, and each
// cut is a choice (matching/docs/AGENT_WORKFLOW.md, "Finding and proving a file"). Its start could
// lie from 0x1EF8C0 to 0x1EFEE0 (patrol_stop.cpp says why). Its data is read last by
// StartLevelFade, which ends at 0x1F0468, and warp_menu.cpp's first from 0x1F0490
// (IsWarpEntryAvailable), so its end is at 0x1F0468 or 0x1F0490, either side of
// GetCurrentWarpEntry; it is at 0x1F0468, with the warp entries. Its name is ours, after the fade.
#include "common.h"
#include "world_load_request.h"
#include "warp_page.h"
#include "globals.h"
#include "game_clock.h"
#include "pad_record.h"
#include "screen_fade.h"
#include "asm_func.h"
#include "functions/colored_triangle_set.h"
#include "functions/display.h"
#include "functions/group_marker.h"
#include "functions/on_off_object.h"
#include "functions/pad_input.h"
#include "functions/screen_element.h"
#include "functions/sound_system.h"
#include "functions/game_progress.h"
#include "functions/world.h"
#include "functions/element_stack.h"
#include "functions/screen_fade.h"
#include "functions/warp_menu.h"
#include "screen_to_gs.h"

// A FadeRequest (screen_fade.h) as SetFadeSkipRequest and StartFadeSkip copy it: its first 16 bytes
// as one unaligned quadword, then its last word. Kept as a view: FadeRequest's own members would be
// copied word by word.
struct FadeRequestBlock {
    QuadP pair;
    s32 mid;
};

#ifdef VERSION_EU
// The element stack read as packed, as PAL writes its resume state: a word store at any alignment
// (swl/swr) from the stack's address.
struct __attribute__((packed)) ElementStackP { u8 pad00[0x30]; s32 resumeState; };
#endif

extern ColoredTriangleSet* g_coloredTriangleSet;
extern s32 g_previousEpisodeIndex;

struct SameAsFixedKey {
    static s32 Of(IdentityKey* t)
    {
        IdentityKey* p;
        p = &g_loadedLevelKey;
        if (t == p) {
            return 1;
        }
        if (p == 0) {
            return 0;
        }
        return ((p->signedWords[2] ^ p->signedWords[6]) ^ (t->signedWords[2] ^ t->signedWords[6])) == 0;
    }
};

struct SameKeys {
    static s32 Of(IdentityKey* t, IdentityKey* o)
    {
        if (t == o) {
            return 1;
        }
        if (o == 0) {
            return 0;
        }
        return ((o->signedWords[2] ^ o->signedWords[6]) ^ (t->signedWords[2] ^ t->signedWords[6])) == 0;
    }
};

// v clamped to [lo, hi].
static inline f32 ClampFloat(f32 v, f32 lo, f32 hi)
{
    f32 c;
    if (v < lo) {
        c = lo;
    } else if (hi < v) {
        c = hi;
    } else {
        c = v;
    }
    return c;
}

// The screen fade element.
ScreenFade g_screenFade = { 0 };

// Puts the fade's mode to RESET and back to IDLE so that it switches off.
void ResetScreenFade(ScreenFade* fade)
{
    fade->mode = SCREEN_FADE_MODE_RESET;
    SetScreenFadeMode(fade, SCREEN_FADE_MODE_IDLE);
}

// Per-frame update of the screen fade by its mode: IDLE checks for a skip, FADING_OUT raises the
// opacity (0.5 s, or 1.5 s for the slow style) and fades the sound out (SetWorldFadeVolume; the
// music too unless the same level is reloaded), then goes to LOADING, which waits for the world load and goes to
// FADING_IN, which lowers the opacity (0.25 s, or 1 s for the slow style) and ends at IDLE. The
// map style leaves the timing to the warp page (HandleWarpPageNotification); the cut style ends
// its fade in with another, quick one.
void UpdateScreenFade(ScreenFade* self, PadRecord* pad)
{
    s32 mode = self->mode;
    f32 elapsed = g_gameClock.elapsed - self->modeStartTime;
    f32 duration;
    f32 progress;
    switch (mode) {
    case SCREEN_FADE_MODE_IDLE:
        if (StartFadeSkip(self, pad, SCREEN_FADE_MODE_FADING_OUT) != 0) return;
        break;
    case SCREEN_FADE_MODE_FADING_OUT:
        if (self->style != SCREEN_FADE_STYLE_MAP) {
            duration = 0.5f;
            if (self->style == SCREEN_FADE_STYLE_SLOW) duration = 1.5f;
            // The music fades with the picture unless the same level is reloaded.
            if (duration < elapsed) {
                mode = SCREEN_FADE_MODE_LOADING;
                SetWorldFadeVolume((self->active.flags & WORLD_LOAD_FLAG_SAME_LEVEL) == 0, 0.0f);
            } else {
                progress = ClampFloat(elapsed / duration, 0.0f, 1.0f);
                self->opacity = progress;
                SetWorldFadeVolume((self->active.flags & WORLD_LOAD_FLAG_SAME_LEVEL) == 0, 1.0f - progress);
            }
        }
        break;
    case SCREEN_FADE_MODE_FADING_IN: {
        s32 style = self->style;
        if (style != SCREEN_FADE_STYLE_MAP) {
            duration = 0.25f;
            if (style == SCREEN_FADE_STYLE_SLOW) duration = 1.0f;
            if (duration < elapsed) {
                if (style == SCREEN_FADE_STYLE_CUT) {   // another, quick fade in
                    self->style = SCREEN_FADE_STYLE_QUICK;
                    self->modeStartTime = g_gameClock.elapsed;
                    self->opacity = 1.0f;
                } else {
                    mode = SCREEN_FADE_MODE_IDLE;
                }
            } else {
                self->opacity = 1.0f - elapsed / duration;
            }
        }
        break;
    }
    case SCREEN_FADE_MODE_LOADING:
        // Wait while no request is left to hand over and the world load is still pending.
        if (!(self->active.kind == FADE_REQUEST_KIND_NONE && g_worldLoadRequest.state != 0)) {
            mode = SCREEN_FADE_MODE_FADING_IN;
        }
        break;
    }
    SetScreenFadeMode(self, mode);
}

// Draws the screen fade when one is active: the quick style is a black full-screen sprite with
// alpha opacity * 255, the slow style draws the colored triangle set at that opacity (or the
// sprite when there is none); the map and cut styles draw nothing.
void DrawScreenFade(ScreenFade* self)
{
    if (g_currentWorld != 0 && g_screenFade.mode != SCREEN_FADE_MODE_IDLE) {
        // Only the quick and slow styles draw; the slow one uses the triangle set when there is one.
        s32 style = self->style;
        if (style != SCREEN_FADE_STYLE_SLOW) {
            if (style < SCREEN_FADE_STYLE_MAP) {
                if (style == SCREEN_FADE_STYLE_QUICK) goto drawSprite;
            }
            return;
        }
        if (g_coloredTriangleSet != 0) {
            DrawColoredTriangles(g_coloredTriangleSet, self->opacity);
            return;
        }
    drawSprite:
        // A black sprite over the whole screen.
        f32 alpha = self->opacity * 255.0f;
        WriteColoredSpritePacket(0, 0, 0, (s32)alpha, 0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, &g_gsPacketWriter);
    }
}

// Starts a screen fade to the request (a level to load) in a style, only if no fade is running:
// ends an active framed caption (PopActiveSequenceElement; a conversation ends on the fade-out in
// UpdateStepSequence, a cutscene keeps running), flags whether the request reloads the level just
// played, and begins FADING_OUT when a world exists, or LOADING straight away.
void StartScreenFade(ScreenFade* self, FadeRequest* request, s32 style)
{
    if (self->mode == SCREEN_FADE_MODE_IDLE) {
        if (g_activeStepSequence != 0) {
            if (g_activeStepSequence->mode != SEQUENCE_MODE_CUTSCENE) {
                PopActiveSequenceElement(g_currentWorld);
            }
        }
        if (request->key == 0 || SameAsFixedKey::Of(request->key)) {
            request->flags |= WORLD_LOAD_FLAG_SAME_LEVEL;
        } else {
            request->flags &= ~WORLD_LOAD_FLAG_SAME_LEVEL;
        }
        self->active = *request;
        self->style = style;
        SetScreenFadeMode(self, g_currentWorld != 0 ? SCREEN_FADE_MODE_FADING_OUT : SCREEN_FADE_MODE_LOADING);
    }
}

// Stores a fade request and its style as the screen fade's skip request (the request is copied as
// its first 16 bytes and its flags word).
void SetFadeSkipRequest(ScreenFade* dst, FadeRequest* request, s32 style)
{
    FadeRequestBlock* src = (FadeRequestBlock*)request;
    s32 flags = src->mid;
    u64 firstHalf = src->pair.lo;
    u64 secondHalf = src->pair.hi;
    ((QuadP*)&dst->skipRequest)->lo = firstHalf;
    ((QuadP*)&dst->skipRequest)->hi = secondHalf;
    dst->skipStyle = style;
    dst->skipRequest.flags = flags;
}

// While the player has no control (the pad select flag is held) and a skip request is stored,
// Start copies it into the active one (flagging whether it reloads the level just played),
// switches the fade to the mode and gives 1; otherwise gives 0.
s32 StartFadeSkip(ScreenFade* self, PadRecord* pad, s32 mode)
{
    if (IsPadSelectFlagHeld(g_currentWorld) != 0 && self->skipRequest.kind != FADE_REQUEST_KIND_NONE && (pad->pressed & PAD_BUTTON_START) != 0) {
        ClearPadPressedBits(pad, PAD_BUTTON_START);
        *(FadeRequestBlock*)&self->active = *(FadeRequestBlock*)&self->skipRequest;
        self->style = self->skipStyle;
        FadeRequest* request = &self->active;
        IdentityKey* levelKey = request->key;
        if (levelKey == 0 || SameKeys::Of(levelKey, &g_loadedLevelKey)) {
            request->flags |= WORLD_LOAD_FLAG_SAME_LEVEL;
        } else {
            request->flags &= ~WORLD_LOAD_FLAG_SAME_LEVEL;
        }
        SetScreenFadeMode(self, mode);
        return 1;
    }
    return 0;
}

LINKER_REMNANT(func_001F0218);

// Switches the screen fade to a mode (nothing if unchanged): leaving LOADING closes the warp page,
// IDLE clears the opacity, FADING_OUT sets up the fade out (for the map style the warp cursor of
// the destination entry, so the page plays the warp; the cut style goes straight to LOADING),
// LOADING queues the request's world load (and sets the opacity to 1), FADING_IN starts fading
// back in (for the map style the new level's map page closes over it, the cut style fades in from
// black).
void SetScreenFadeMode(ScreenFade* self, s32 mode)
{
    if (self->mode == mode) return;
    if (self->mode == SCREEN_FADE_MODE_LOADING) {
        if (g_currentWarpPage != 0) {
            SetWarpPageMode(g_currentWarpPage, WARP_PAGE_CLOSED);
        }
    }
    switch (mode) {
    case SCREEN_FADE_MODE_IDLE:
        self->opacityWord = 0;
        break;

    // LOADING: hand the fade's request to the world loader; the screen stays black.
    case SCREEN_FADE_MODE_LOADING:
    loading:
        if (self->active.kind != FADE_REQUEST_KIND_NONE) {
            FadeRequest* request = &self->active;
            QueueWorldLoad(&g_worldLoadRequest, (WorldKeyBlock*)request->key, request->arrivalKeyA, request->arrivalKeyB, request->flags);
        }
        self->active.kind = FADE_REQUEST_KIND_NONE;
        self->opacity = 1.0f;
        self->skipRequest.kind = FADE_REQUEST_KIND_NONE;
        break;

    // FADING_OUT: the map style first puts the warp cursor on the destination (its level, or the
    // hideout's entry for episode 0), which opens the page or starts its WARPING; without a page or
    // a known level it falls back to the quick style. The cut style skips to LOADING.
    case SCREEN_FADE_MODE_FADING_OUT:
        switch (self->style) {
        case SCREEN_FADE_STYLE_MAP: {
            s32 levelId = GetLevelIdByKey((LevelInfo*)self->active.key);
            s32 episode = levelId >> 8;
            s32 level = levelId & 0xFF;
            if (g_currentWarpPage != 0 && levelId != -1) {
                s32 cursor = WARP_ENTRY_HIDEOUT;
                if (episode != 0) cursor = level;
                SetWarpCursor(g_currentWarpPage, cursor, WARP_OPEN_FROM_FADE);
                ShowLetterbox(g_currentWorld);
            } else {
                self->style = SCREEN_FADE_STYLE_QUICK;
            }
            break;
        }
        case SCREEN_FADE_STYLE_CUT:
            mode = SCREEN_FADE_MODE_LOADING;
            goto loading;
        }
#ifdef VERSION_EU
        // PAL also makes the fade the stack's resume state, with a word store at any alignment
        ((ElementStackP*)&g_elementStack)->resumeState = ELEMENT_STACK_SCREEN_FADE;
#endif
        SetElementStackState(&g_elementStack, ELEMENT_STACK_SCREEN_FADE);
        break;

    // FADING_IN: the map style closes the map page over the new level (CLOSING, which announces the
    // level), or turns into the cut style without one; the cut style fades up from black. The test
    // against the stack's resume state is a test for the hideout: ELEMENT_STACK_HIDEOUT has the map
    // style's number, 2, and StartHideout has just set it. The hideout's pages are not made current
    // by StartWarpPage (episode 0), so the page of the episode just left is taken.
    case SCREEN_FADE_MODE_FADING_IN:
        switch (self->style) {
        case SCREEN_FADE_STYLE_MAP:
            if (self->style == g_elementStack.resumeState) {
                s32 episodeIndex = g_previousEpisodeIndex;
                if (episodeIndex != -1) {
                    g_mapScreenList.current = g_mapScreenList.nodes[episodeIndex];
                }
            }
            if (g_mapScreenList.current != 0) {
                g_mapScreenList.current->openKind = WARP_OPEN_FROM_FADE;
                SetWarpPageMode(g_mapScreenList.current, WARP_PAGE_CLOSING);
            } else {
                self->style = SCREEN_FADE_STYLE_CUT;
            }
            break;
        case SCREEN_FADE_STYLE_CUT:
            FadeScreenToBlack(0.25f);
            self->style = SCREEN_FADE_STYLE_QUICK;
            break;
        }
        break;
    }
    self->mode = mode;
    self->modeStartTime = g_gameClock.elapsed;
}

// Starts the screen fade, in a style, to load a level and arrive at an arrival point.
// The request's arrivalKeyB (the second arrival key QueueWorldLoad passes on) is never set: it is
// whatever the stack held, and StartScreenFade keeps it. Harmless while the first key is -1
// (FindArrivalPoint then ignores the second); nothing may rely on its value.
void StartLevelFade(IdentityKey* levelKey, s32 arrivalKey, s32 style)
{
    FadeRequest request;
    request.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    request.key = levelKey;
    request.arrivalKeyA = arrivalKey;
    request.flags = 0;
    StartScreenFade(&g_screenFade, &request, style);
}
