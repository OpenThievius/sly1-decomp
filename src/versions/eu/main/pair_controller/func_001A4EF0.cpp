// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#define F(o, off) (*(f32*)((u8*)(o) + (off)))
#define W(o, off) (*(s32*)((u8*)(o) + (off)))
#define P(o, off) (*(void**)((u8*)(o) + (off)))
#define O(o, off) (*(PairController**)((u8*)(o) + (off)))
#include "pal_screen_element.h"
// PAL: the Binocucom screen's sequence is at 0x5B0 (not 0x324) and the count caption's target and limit
// at 0x574 and 0x578 (not 0x264 and 0x268).
// The child stored through a packed view in state 1, as US stores it through PtrP.
struct __attribute__((packed)) PalBinocucomScreenPacked { u8 pad0[0x5B0]; s32 sequence; };

// Switches the controller's state: 1 shows a caption from object 0x33B (some entry variants); 2
// points the count caption at the finished and limit counts and becomes the world's active
// follower; 5 shows 0x33D, sets the active objects to state 8 and resets the assist level and
// extra-life meter; 3 shows 0x33E and sets unpaired ones to 7; 4 opens pause page 0x1A; 6 sets
// the watched object to state 3.
void SetPairControllerState(PairController* self, s32 state)
{
    PairController* o;
    void* v;
    ListFrame frame;
    if (W(self, 0x650) == state) return;
    W(self, 0x650) = state;
    F(self, 0x654) = g_gameClock.time;
    W(self, 0x658) = 0;
    switch (state) {
    case 0:
        break;
    case 1: {
        if (W(self, 0x64C) < 3) {
            if (W(self, 0x64C) >= 0) {
                if (g_currentLevel->f14) {
                    W(self, 0x658) = 0;
                } else {
                    P(self, 0x658) = FindFirstObjectById(self->world, 0x105, 0x33B, 0);
                }
            }
        }
        s32 w = W(self, 0x658);
        if (w) {
            ((PalBinocucomScreenPacked*)&g_binocucomScreen)->sequence = w;
            PushStackElement(&g_elementStack, &g_binocucomScreen);
        }
        break;
    }
    case 2: {
        ((PalCounterCaption*)&g_pairControllerCountCaption)->target = &self->finishedCount;
        ((PalCounterCaption*)&g_pairControllerCountCaption)->limit = &self->spawnLimit;
        SetWorldActiveFollower(self->world, self);
        break;
    }
    case 5:
        v = FindFirstObjectById(self->world, 0x105, 0x33D, 0);
        P(self, 0x658) = v;
        if (v) {
            ((PalBinocucomScreen*)&g_binocucomScreen)->sequence = v;
            PushStackElement(&g_elementStack, &g_binocucomScreen);
        }
        for (o = O(self, 0x384); o; o = O(o, 0x5B0)) SetPairedState((PairedObject*)o, 8);
        ResetAssist(&g_assistController);
        break;
    case 3:
        v = FindFirstObjectById(self->world, 0x105, 0x33E, 0);
        P(self, 0x658) = v;
        if (v) {
            ((PalBinocucomScreen*)&g_binocucomScreen)->sequence = v;
            PushStackElement(&g_elementStack, &g_binocucomScreen);
        }
        for (o = O(self, 0x384); o; o = O(o, 0x5B0)) {
            BaseObject* l = (BaseObject*)P(o, 0x55C);
            if (l == 0 || l->parent != o) SetPairedState((PairedObject*)o, 7);
        }
        RaiseAssistForFailure(&g_assistController, 1.0f);
        break;
    case 4:
        SetPauseMenuLayerPage((PauseMenu*)&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_TRY_AGAIN_2);
        break;
    case 6:
        SetWalkerColliderState((WalkerCollider*)(P(self, 0x354)), 3);
        g_buttonHintElement.vt->hide(&g_buttonHintElement);
        break;
    }
}
#undef F
#undef W
#undef P
#undef O
