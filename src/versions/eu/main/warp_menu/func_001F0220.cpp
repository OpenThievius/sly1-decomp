// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL reads the map screen's list (g_mapScreenList) at its current page, 0x570, and stores 8 in the element stack's
// resume state (unaligned) before SetElementStackState.
// The element stack read as packed, as PAL writes its resume state: a word store at any alignment
// (swl/swr) from the stack's address.
struct __attribute__((packed)) ElementStackP { u8 pad00[0x30]; s32 resumeState; };

// Switches the screen fade to a mode, as US's SetScreenFadeMode; fading out also makes 8 the
// element stack's resume state.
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
            QueueWorldLoad((WorldLoadRequest*)&g_worldLoadRequest, (WorldKeyBlock*)request->key, request->arrivalKeyA, request->arrivalKeyB, request->flags);
        }
        self->active.kind = FADE_REQUEST_KIND_NONE;
        self->opacity = 1.0f;
        self->skipRequest.kind = FADE_REQUEST_KIND_NONE;
        break;

    // FADING_OUT: the map style first puts the warp cursor on the destination; without a page or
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
                ShowCountedScreenElement(g_currentWorld);
            } else {
                self->style = SCREEN_FADE_STYLE_QUICK;
            }
            break;
        }
        case SCREEN_FADE_STYLE_CUT:
            mode = SCREEN_FADE_MODE_LOADING;
            goto loading;
        }
        ((ElementStackP*)&g_elementStack)->resumeState = 8;
        SetElementStackState(&g_elementStack, ELEMENT_STACK_SCREEN_FADE);
        break;

    // FADING_IN: the map style reopens the map page (the previous episode's when the stack's
    // resume state equals the style), or turns into the cut style without one; the cut style
    // fades up from black.
    case SCREEN_FADE_MODE_FADING_IN:
        switch (self->style) {
        case SCREEN_FADE_STYLE_MAP:
            if (self->style == g_elementStack.resumeState) {
                s32 episodeIndex = g_previousEpisodeIndex;
                if (episodeIndex != -1) {
                    ((PalWarpPageList*)&g_mapScreenList)->current = ((PalWarpPageList*)&g_mapScreenList)->nodes[episodeIndex];
                }
            }
            if (((PalWarpPageList*)&g_mapScreenList)->current != 0) {
                ((PalWarpPageList*)&g_mapScreenList)->current->openKind = WARP_OPEN_FROM_FADE;
                SetWarpPageMode(((PalWarpPageList*)&g_mapScreenList)->current, WARP_PAGE_CLOSING);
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
