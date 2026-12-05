// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: self/hud fields 0x310 further on, screen-position clamps 438..874 and 15..129 at PAL-only
// floats, per-language text ids (157..161) through GetTextTableEntry, and a text-scan in menu 20
extern CardSlot D_eu_00255538[];
extern f32 D_eu_0026BB30;
extern f32 D_eu_0026BB34;
extern u8 D_eu_00263550[];
extern u16 D_eu_00263558[];
const char* GetTextTableEntry(s32 id);
#define PAL_COMPLETION_CAPTION ((PalCounterCaption*)&g_completionPercentCaption)
// Slot 4 (handlePad): the menu's input each frame while it is on top of the element stack, as
// US's.
void UpdatePauseMenu(PalPauseMenu* self)
{
    GameProgress* g = g_saveData;
    PalMenuPage* row = &((PalMenuPage*)g_pauseMenuPages)[self->page];
    s32 on;
    s32 n;
    PadRecord* pad;

    // The counter captions show on the main page, except in seven special levels.
    on = 0;
    switch ((g->episodeIndex << 8) | g->levelIndex) {
    case 0x106:
    case 0x204:
    case 0x304:
    case 0x307:
    case 0x407:
    case 0x502:
    case 0x504:
        break;
    default:
        on = self->page == 0;
        break;
    }
    if (on) {
        g_livesCaption.vt->show(&g_livesCaption);
        g_clueBottleCaption.vt->show(&g_clueBottleCaption);
        g_keyCountCaption.vt->show(&g_keyCountCaption);
        g_coinCountCaption.vt->show(&g_coinCountCaption);
    } else {
        g_livesCaption.vt->hide(&g_livesCaption);
        g_clueBottleCaption.vt->hide(&g_clueBottleCaption);
        g_keyCountCaption.vt->hide(&g_keyCountCaption);
        g_coinCountCaption.vt->hide(&g_coinCountCaption);
    }
    switch (self->page) {
    case 0:
    case 11:
    case 17:
        PAL_COMPLETION_CAPTION->own = ComputeCompletionPercent(g_saveData);
        PAL_COMPLETION_CAPTION->target = &PAL_COMPLETION_CAPTION->own;
        g_completionPercentCaption.vt->show(&g_completionPercentCaption);
        break;
    default:
        g_completionPercentCaption.vt->hide(&g_completionPercentCaption);
        break;
    }
    if (self->sound != 0) {
        if (CheckStreamVoicePending() != 0) {
            PollIopCommands();
        }
        self->sound = HasStreamVoice();
    }
    // Moving the cursor works at once; the buttons wait until the box has been shown 0.1 seconds.
    s32 ready = 1;
    if (self->queued != 0 || self->mode != 2 || !(0.1f < g_elapsedTime - self->since)) {
        ready = 0;
    }
    pad = &g_padRecord;
    if (row->count == 0) {
        n = 0;
    } else if (row->vertical != 0) {
        n = GetPadVerticalStep(pad);
    } else {
        n = GetPadHorizontalStep(pad);
    }
    if (n > 0) {
        self->cursor = (self->cursor + 1) % row->count;
        StartSoundEffect(0x79, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    if (n < 0) {
        self->cursor = (self->cursor + row->count - 1) % row->count;
        StartSoundEffect(0x79, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    if (!ready) {
        return;
    }
    // Triangle or Start cancels, Square erases the slot under the cursor, Cross accepts.
    if (pad->flags & 0x810) {
        ClearPadPressedBits(&g_padRecord, 0x810);
        CancelPauseMenuPage(self);
        return;
    }
    if (pad->flags & 0x80) {
        ClearPadPressedBits(&g_padRecord, 0x80);
        if (self->page == 11 || self->page == 16) {
            CardSlot* e = &D_eu_00255538[row->items[self->cursor]];
            if (e->totalTime != 0.0f) {
                g_cardSlotInAction = e;
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_CONFIRM_ERASE);
            }
        }
        return;
    }
    if (pad->flags & 0x40) {
        ClearPadPressedBits(&g_padRecord, 0x40);
        ActivatePauseMenuSelection(self);
        return;
    }
    // What each page does every frame.
    switch (self->page) {
    // Screen position: the d-pad's pressure moves the picture, clamped, in both DISPLAY registers.
    case 24: {
        f32 a = GetPadButtonAnalog(pad, 0);
        f32 dx = a - GetPadButtonAnalog(pad, 1);
        f32 b = GetPadButtonAnalog(pad, 3);
        f32 dy = b - GetPadButtonAnalog(pad, 2);
        f32 v;
        if (dx == 0.0f && dy == 0.0f) {
            return;
        }
        D_eu_0026BB30 = ClampHelper::Of(D_eu_0026BB30 + dx * g_screenAdjustRateX, 438.0f, 874.0f);
        v = ClampHelper::Of(D_eu_0026BB34 + dy * g_screenAdjustRateY.verticalRate, 15.0f, 129.0f);
        D_eu_0026BB34 = v;
        {
            DisplayPositionRegs* gs = &g_displayRegisters;
            s32 h = ConvertFloatToU32(D_eu_0026BB30);
            DisplayReg64 ra = gs->displayRegB;
            DisplayReg32 rb = gs->displayRegA;
            ra.lo = h;
            rb.lo = h;
            gs->displayRegB = ra;
            gs->displayRegA = rb;
            s32 w = ConvertFloatToU32(v);
            ra.mid = w & ~1;
            rb.mid = w & 0x7FE;
            gs->displayRegB = ra;
            gs->displayRegA = rb;
        }
        break;
    }
    // Save, new and load game: close when the card goes; the hint names what Cross and Square do.
    case 11:
    case 16:
    case 17:
        if (g_memoryCard.displayMode != 1) {
            CancelPauseMenuPage(self);
            return;
        } else {
            s32 id = row->items[self->cursor];
            if ((u32)(id - 10) < 3) {
                CardSlot* e = &D_eu_00255538[id];
                if (self->page == 16) {
                    if (e->totalTime != 0.0f) { g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(157)); } else { g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(158)); }
                } else if (self->page == 17) {
                    if (e->totalTime != 0.0f) { g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(159)); } else { g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(158)); }
                } else {
                    if (e->totalTime != 0.0f) { g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(160)); } else { g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(161)); }
                }
                g_buttonHintElement.vt->show(&g_buttonHintElement);
            } else {
                g_buttonHintElement.vt->hide(&g_buttonHintElement);
            }
        }
        break;
    case 18:
        if (g_memoryCard.displayMode != 1) {
            CancelPauseMenuPage(self);
        }
        break;
    // The autosave notice: find the "&" glyph code in the 16-bit title and keep its glyph cycling.
    case 20: {
        u16* p;
        s32 found;
        if (g_memoryCard.displayMode != 1) {
            CancelPauseMenuPage(self);
        }
        found = 0;
        p = (u16*)GetTextTableEntry(row->title);
        for (;;) {
            u16 c = p[0];
            u16 d;
            if (c == 0) {
                break;
            }
            d = p[1];
            if (d == 0) {
                break;
            }
            if (c == 38 && (d == D_eu_00263558[1] || d == D_eu_00263550[1])) {
                found = 1;
                break;
            }
            p++;
        }
        if (found) {
            p[2] = GetCyclingGlyph();
        }
        break;
    }
    // The card notices close themselves once D_00264A4C reaches 5.
    case 3:
    case 4:
    case 7:
    case 10:
    case 32:
        if (D_00264A4C == 5) {
            SetPauseMenuLayerPage((PalPauseMenu*)&g_pauseMenuElement, 1, PAUSE_MENU_PAGE_NONE);
        }
        break;
    // Formatting, creating the save file, saving and erasing wait for the background job.
    case 5: {
        BackgroundJob* p = &g_backgroundJob;
        if (IsBackgroundJobRunning(p) == 0) {
            if (p->result == 0) {
                StartBackgroundJob(p, (void*)(void (*)(MemoryCard*))CreateMemoryCardSaveFiles, ((u8*)&g_memoryCard));
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_CREATING_SAVE_FILE);
            } else {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_FORMAT_FAILED);
            }
        }
        break;
    }
    case 8: {
        BackgroundJob* p = &g_backgroundJob;
        if (IsBackgroundJobRunning(p) == 0) {
            if (p->result == 0) {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
            } else {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_CREATE_FAILED);
            }
        }
        break;
    }
    case 12: {
        BackgroundJob* p = &g_backgroundJob;
        if (IsBackgroundJobRunning(p) == 0) {
            if (p->result == 0) {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
                if (self->stage == 2) {
                    StartPauseMenuExitFade();
                }
            } else {
                SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_OPTIONS);
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_SAVE_FAILED);
            }
        }
        break;
    }
    case 19: {
        BackgroundJob* p = &g_backgroundJob;
        if (IsBackgroundJobRunning(p) == 0) {
            g_cardSlotInAction = 0;
            if (p->result == 0) {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
            } else {
                SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_OPTIONS);
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_SAVE_FAILED);
            }
        }
        break;
    }
    }
}
