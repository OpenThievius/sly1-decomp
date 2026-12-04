// SPDX-License-Identifier: CC0-1.0
// PAL: calls func_0018C178(g, 1) before func_0018C568 and handles a third button (0x10) when D_eu_002636EC >= 2
extern s32 D_eu_002636EC;
struct G2_1E9108_eu { u8 pad[0x570]; WarpPage* f570; };
extern void PushStackElement(ElementStack* o, G2_1E9108_eu* g);
extern void SetMemoryCardDisplayMode(MemoryCard* g, s32 a);

void UpdateElementStack(ElementStack* obj)
{
    f32 d = g_gameClock.elapsed - obj->stateTime;
    s32 s1 = obj->state;
    PadRecord* s2;
    s32 s5;
    if (g_padRouting & 4) {
        s2 = &g_padRecord;
    } else {
        s2 = &g_blankPadRecord;
    }
    s5 = 0;
    if (g_padSelectFlags & 0x80) {
        if (0.1f < g_gameClock.time) {
            ClearPadSelectFlags(0x80);
        }
    }
    switch (obj->state) {
    case 0: {
        s32 a2 = 0;
        if (D_002701B8 == 0) {
            s32 m = g_memoryCard.displayMode;
            if (m == 2 || (m == 1 && g_memoryCard.state == 5)) {
                a2 = 1;
            }
        }
        if (a2) {
            StartObjectSubGroupFinish((ObjectSubGroup*)FindActiveObjectSubGroup());
        }
        break;
    }
    case 1: {
        u32 v = s2->flags;
        if (v & 0x800) {
            s32 t;
            ClearPadPressedBits(s2, 0x800);
            t = g_memoryCard.i4F48;
            g_memoryCard.i4F44 = t;
            if (t) {
                SetMemoryCardDisplayMode(&g_memoryCard, 1);
                ApplyMemoryCardImage(&g_memoryCard);
            } else {
                ResetGameProgress(g_saveData);
            }
            ResumeAtSavedLevel();
            s1 = obj->state;
        } else if (v & 0x100) {
            ClearPadPressedBits(s2, 0x100);
            SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_OPTIONS);
            s1 = obj->state;
        } else if (D_eu_002636EC >= 2 && (v & 0x10)) {
            ClearPadPressedBits(s2, 0x10);
            SetPauseMenuLayerPage(&g_pauseMenuElement, 0, 0x21);    // a page only PAL has; its title is on the disc
            s1 = obj->state;
        }
        break;
    }
    case 3: {
        if (g_padSelectFlags & 2) break;
        if (g_screenFade.mode) break;
        {
            u32 v = s2->flags;
            if ((v & 0x800) || (s2->connectionMode == 1 && 5.0f <= g_gameClock.time)) {
                SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_PAUSED);
                s1 = obj->state;
                ClearPadPressedBits(s2, 0x800);
            } else if ((v = s2->flags) & 0x100) {
                G2_1E9108_eu* g2 = (G2_1E9108_eu*)&g_mapScreenList;
                WarpPage* x = g2->f570;
                if (x == 0) break;
                if (x->mode) break;
                PushStackElement(obj, g2);
                s1 = obj->state;
                ClearPadPressedBits(s2, 0x100);
            }
        }
        break;
    }
    case 4:
        if (d <= 0.2f) {
            ApplyStackTimeScale(obj, (0.2f - d) * 5.0f);
        } else {
            s1 = 5;
        }
        break;
    case 6:
        if (d <= 0.5f) {
            ApplyStackTimeScale(obj, d + d);
        } else {
            s1 = 3;
        }
        break;
    case 2:
    case 5:
    case 7:
        s5 = 1;
        break;
    case 8:
    default:
        break;
    }
    SetElementStackState(obj, s1);
    {
        ScreenElement* e = obj->items[obj->count - 1];
        if (e) {
            if (e->vt->handlePad) {
                e->vt->handlePad(e, s2);
            }
        } else if (s5) {
            SetElementStackState(obj, 3);
        }
    }
    StepDiscSectorCheck();
    UpdateScreenElements();
}
