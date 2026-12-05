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
    if (self->mode == mode) goto L0410;
    if (self->mode == 2) {
        if (g_currentWarpPage != 0) {
            SetWarpPageMode(g_currentWarpPage, 0);
        }
    }
    if (mode == 1) goto L02E0;
    if (mode < 2) {
        if (mode == 0) {
            self->opacityWord = 0;
            goto L0400;
        }
        self->mode = mode;
        goto L0404;
    }
    if (mode == 2) goto L02A0;
    if (mode == 3) goto L0374;
    self->mode = mode;
    goto L0404;

    // LOADING: hand the fade's request to the world loader; the screen stays black.
L02A0:
    if (self->active.kind != 0) {
        FadeRequest* q = &self->active;
        QueueWorldLoad((WorldLoadRequest*)&g_worldLoadRequest, (WorldKeyBlock*)q->key, q->arrivalKeyA, q->arrivalKeyB, q->flags);
    }
    self->active.kind = 0;
    self->opacity = 1.0f;
    self->skipRequest.kind = 0;
    goto L0400;

    // FADING_OUT: the map style first puts the warp cursor on the destination; without a page or
    // a known level it falls back to the quick style.
L02E0:
    {
        s32 v = self->style;
        if (v == 2) goto L0300;
        if (v == 3) goto L0354;
        goto L0364;
    }

L0300:
    {
        s32 v = GetLevelIdByKey((LevelInfo*)self->active.key);
        s32 episode = v >> 8;
        s32 level = v & 0xFF;
        if (g_currentWarpPage == 0) goto L034C;
        if (v == -1) goto L034C;
        s32 cursor = 10;
        if (episode != 0) cursor = level;
        SetWarpCursor(g_currentWarpPage, cursor, 3);
        ShowCountedScreenElement(g_currentWorld);
        goto L0364;
    }

L034C:
    self->style = 0;
    goto L0364;

L0354:
    mode = 2;
    goto L02A0;

L0364:
    ((ElementStackP*)&g_elementStack)->resumeState = 8;
    SetElementStackState(&g_elementStack, 8);
    self->mode = mode;
    goto L0404;

    // FADING_IN: the map style reopens the map page; the cut style fades up from black.
L0374:
    {
        s32 a = self->style;
        if (a == 2) goto L038C;
        if (a == mode) goto L03EC;
        self->mode = mode;
        goto L0404;
    }

L038C:
    {
        if (self->style == g_elementStack.resumeState) {
            s32 idx = g_previousEpisodeIndex;
            if (idx != -1) {
                ((PalWarpPageList*)&g_mapScreenList)->current = ((PalWarpPageList*)&g_mapScreenList)->nodes[idx];
            }
        }
        if (((PalWarpPageList*)&g_mapScreenList)->current != 0) {
            ((PalWarpPageList*)&g_mapScreenList)->current->openKind = 3;
            SetWarpPageMode(((PalWarpPageList*)&g_mapScreenList)->current, 4);
            self->mode = mode;
            goto L0404;
        }
        self->style = 3;
        goto L0400;
    }

L03EC:
    FadeScreenToBlack(0.25f);
    self->style = 0;
    goto L0400;

L0400:
    self->mode = mode;
L0404:
    self->modeStartTime = g_gameClock.elapsed;
L0410:
    return;
}
