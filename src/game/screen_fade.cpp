// SPDX-License-Identifier: CC0-1.0
// The screen fade between levels (g_screenFade, screen_fade.h): its start, skip, update and draw.
#include "common.h"
#include "binocucom.h"
#include "element_stack.h"
#include "world_load_request.h"
#include "warp_page.h"
#include "step_sequence.h"
#include "game_clock.h"
#include "pad_record.h"
#include "screen_fade.h"
#include "functions/raccoon_logo.h"
#include "functions/display.h"
#include "functions/draw_requests.h"
#include "functions/world_load.h"
#include "functions/pad_input.h"
#include "functions/sound_system.h"
#include "functions/game_progress.h"
#include "functions/world.h"
#include "functions/world_builtins.h"
#include "functions/element_stack.h"
#include "functions/screen_fade.h"
#include "functions/warp_menu.h"
#include "functions/game_clock.h"
#include "functions/render_frame.h"
#include "functions/screen_element.h"
#include "screen_to_gs.h"
#include "scalar_math.h"
#include "object_finder.h"
#include "game_progress.h"

// How long the picture takes to fade, in seconds, in the slow style and in the others.
#define SLOW_FADE_OUT_TIME 1.5f
#define FADE_OUT_TIME 0.5f
#define SLOW_FADE_IN_TIME 1.0f
#define FADE_IN_TIME 0.25f

ScreenFade g_screenFade = { 0 };

// Switches the fade off, whatever it was doing.
void ResetScreenFade(ScreenFade* fade)
{
    fade->mode = SCREEN_FADE_MODE_RESET;
    SetScreenFadeMode(fade, SCREEN_FADE_MODE_IDLE);
}

// Per-frame update: fades the picture and the sound out, waits for the level to load and fades back
// in. While idle, Start may skip a scene. The map style leaves the timing to the warp page
// (HandleWarpPageNotification).
void UpdateScreenFade(ScreenFade* self, PadRecord* pad)
{
    s32 mode = self->mode;
    f32 elapsed = g_gameClock.elapsed - self->modeStartTime;
    switch (mode) {
    case SCREEN_FADE_MODE_IDLE:
        if (StartFadeSkip(self, pad, SCREEN_FADE_MODE_FADING_OUT)) {
            return;
        }
        break;
    case SCREEN_FADE_MODE_FADING_OUT:
        if (self->style != SCREEN_FADE_STYLE_MAP) {
            f32 duration = self->style == SCREEN_FADE_STYLE_SLOW ? SLOW_FADE_OUT_TIME : FADE_OUT_TIME;
            // The music fades with the picture unless the same level is reloaded.
            if (duration < elapsed) {
                mode = SCREEN_FADE_MODE_LOADING;
                SetWorldFadeVolume((self->active.flags & WORLD_LOAD_FLAG_SAME_LEVEL) == 0, 0.0f);
            } else {
                self->opacity = ClampBetween(elapsed / duration, 0.0f, 1.0f);
                SetWorldFadeVolume((self->active.flags & WORLD_LOAD_FLAG_SAME_LEVEL) == 0, 1.0f - self->opacity);
            }
        }
        break;
    case SCREEN_FADE_MODE_FADING_IN:
        if (self->style != SCREEN_FADE_STYLE_MAP) {
            f32 duration = self->style == SCREEN_FADE_STYLE_SLOW ? SLOW_FADE_IN_TIME : FADE_IN_TIME;
            if (duration < elapsed) {
                if (self->style == SCREEN_FADE_STYLE_CUT) {     // fade in once more, quickly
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
    case SCREEN_FADE_MODE_LOADING:
        // Wait for the world load the request was handed to.
        if (self->active.kind != FADE_REQUEST_KIND_NONE || !g_worldLoadRequest.queued) {
            mode = SCREEN_FADE_MODE_FADING_IN;
        }
        break;
    }
    SetScreenFadeMode(self, mode);
}

// Draws the fade over the screen: black for the quick style, a wipe through Sly's raccoon logo for the
// slow one when the level has it; the map and cut styles draw nothing.
void DrawScreenFade(ScreenFade* self)
{
    if (g_currentWorld && g_screenFade.mode != SCREEN_FADE_MODE_IDLE) {
        switch (self->style) {
        case SCREEN_FADE_STYLE_SLOW:
            if (g_raccoonLogo) {
                DrawRaccoonLogoWipe(g_raccoonLogo, self->opacity);
                return;
            }
            // fall through: without the logo it is black too
        case SCREEN_FADE_STYLE_QUICK:
            WriteColoredSpritePacket(0, 0, 0, (s32)(self->opacity * 255.0f), 0.0f, 0.0f, SCREEN_WIDTH,
                                     SCREEN_HEIGHT, &g_gsPacketWriter);
            break;
        case SCREEN_FADE_STYLE_MAP:
        case SCREEN_FADE_STYLE_CUT:
            break;
        }
    }
}

// Marks whether the request loads the level just played again, which a request without a level does.
static inline void FlagSameLevelRequest(FadeRequest* request)
{
    if (!request->key || IsSameDiscFile(&g_worldLoadRequest.current, request->key)) {
        request->flags |= WORLD_LOAD_FLAG_SAME_LEVEL;
    } else {
        request->flags &= ~WORLD_LOAD_FLAG_SAME_LEVEL;
    }
}

// Starts a fade in a style to the request's level, unless one is running. The framed caption on screen ends at
// once and a conversation as the screen fades out (UpdateStepSequence), but a cutscene keeps running. Without a
// world there is nothing to fade out: the load starts at once.
void StartScreenFade(ScreenFade* self, FadeRequest* request, s32 style)
{
    if (self->mode == SCREEN_FADE_MODE_IDLE) {
        if (g_binocucomScreen.sequence && g_binocucomScreen.sequence->mode != SEQUENCE_MODE_CUTSCENE) {
            PopActiveSequenceElement(g_currentWorld);
        }
        FlagSameLevelRequest(request);
        self->active = *request;
        self->style = style;
        SetScreenFadeMode(self, g_currentWorld ? SCREEN_FADE_MODE_FADING_OUT : SCREEN_FADE_MODE_LOADING);
    }
}

// Stores the load that Start skips the current scene to, and the style of its fade.
void SetFadeSkipRequest(ScreenFade* self, FadeRequest* request, s32 style)
{
    self->skipRequest = *request;
    self->skipStyle = style;
}

// During a scene that holds the pad and has a skip request, Start carries the request out and
// switches the fade to the mode. Returns whether it did.
s32 StartFadeSkip(ScreenFade* self, PadRecord* pad, s32 mode)
{
    if (IsPadSelectFlagHeld(g_currentWorld) && self->skipRequest.kind != FADE_REQUEST_KIND_NONE
        && (pad->pressed & PAD_BUTTON_START)) {
        ClearPadPressedBits(pad, PAD_BUTTON_START);
        self->active = self->skipRequest;
        self->style = self->skipStyle;
        FlagSameLevelRequest(&self->active);
        SetScreenFadeMode(self, mode);
        return 1;
    }
    return 0;
}

// Puts the warp cursor on the destination, which opens the map page or starts its warp; without a page or a known level
// the fade falls back to the quick style.
static inline void OpenMapForFade(ScreenFade* self)
{
    s32 levelId = GetLevelIdByKey(self->active.key);
    s32 episode = LEVEL_EPISODE(levelId);
    s32 level = LEVEL_INDEX(levelId);
    if (g_warpMenu.current && levelId != LEVEL_NONE) {
        s32 cursor = episode == EPISODE_PROLOGUE ? WARP_ENTRY_HIDEOUT : level;
        SetWarpCursor(g_warpMenu.current, cursor, WARP_OPEN_FROM_FADE);
        ShowLetterbox(g_currentWorld);
    } else {
        self->style = SCREEN_FADE_STYLE_QUICK;
    }
}

// Hands the fade's request, if it has one, to the world loader and drops a waiting skip. The fade stays at its fullest.
static inline void HandRequestToLoader(ScreenFade* self)
{
    if (self->active.kind != FADE_REQUEST_KIND_NONE) {
        FadeRequest* request = &self->active;
        QueueWorldLoad(&g_worldLoadRequest, request->key, request->arrivalPointId, request->arrivalScopeId,
                       request->flags);
    }
    self->active.kind = FADE_REQUEST_KIND_NONE;
    self->opacity = 1.0f;
    self->skipRequest.kind = FADE_REQUEST_KIND_NONE;
}

// Switches the fade to a mode and does the mode's set-up. Leaving LOADING closes the map page the
// map style showed over the load.
void SetScreenFadeMode(ScreenFade* self, s32 mode)
{
    if (self->mode == mode) {
        return;
    }
    if (self->mode == SCREEN_FADE_MODE_LOADING && g_warpMenu.current) {
        SetWarpPageMode(g_warpMenu.current, WARP_PAGE_CLOSED);
    }
    switch (mode) {
    case SCREEN_FADE_MODE_IDLE:
        self->opacity = 0.0f;
        break;

    case SCREEN_FADE_MODE_LOADING:
    loading:
        HandRequestToLoader(self);
        break;

    case SCREEN_FADE_MODE_FADING_OUT:
        switch (self->style) {
        case SCREEN_FADE_STYLE_MAP:
            OpenMapForFade(self);
            break;
        case SCREEN_FADE_STYLE_CUT:
            // A cut does not fade out: it loads at once.
            mode = SCREEN_FADE_MODE_LOADING;
            goto loading;
        }
#ifdef VERSION_EU
        g_elementStack.resumeState = ELEMENT_STACK_SCREEN_FADE;
#endif
        SetElementStackState(&g_elementStack, ELEMENT_STACK_SCREEN_FADE);
        break;

    case SCREEN_FADE_MODE_FADING_IN:
        switch (self->style) {
        case SCREEN_FADE_STYLE_MAP:
            // Close the map page over the new level, or turn to the cut style without one. The hideout has no page of
            // its own: the page to close there is that of the episode just left.
            if (g_elementStack.resumeState == ELEMENT_STACK_HIDEOUT && g_previousEpisodeIndex != EPISODE_NONE) {
                g_warpMenu.current = g_warpMenu.pages[g_previousEpisodeIndex];
            }
            if (g_warpMenu.current) {
                g_warpMenu.current->openKind = WARP_OPEN_FROM_FADE;
                SetWarpPageMode(g_warpMenu.current, WARP_PAGE_CLOSING);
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
// Bug: leaves arrivalScopeId unset, so a stray value can pick the object the arrival point is looked for under.
void StartLevelFade(const DiscFileKey* levelKey, s32 arrivalPointId, s32 style)
{
    FadeRequest request;
    request.kind = FADE_REQUEST_KIND_LOAD_LEVEL;
    request.key = levelKey;
    request.arrivalPointId = arrivalPointId;
    request.flags = 0;
    StartScreenFade(&g_screenFade, &request, style);
}
