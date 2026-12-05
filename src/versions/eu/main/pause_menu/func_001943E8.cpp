// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: self/hud fields 0x310 further on, screen-position clamps 438..874 and 15..129 at PAL-only
// floats, per-language hint texts through GetTextTableEntry, and a text-scan on the autosave notice.
extern CardSlot D_eu_00255538[];
extern f32 D_eu_0026BB30;   // PAL's g_screenAdjustX
extern f32 D_eu_0026BB34;   // PAL's g_screenAdjustY
extern u8 D_eu_00263550[];
extern u16 D_eu_00263558[];
const char* GetTextTableEntry(s32 id);
#define PAL_COMPLETION_CAPTION ((PalCounterCaption*)&g_completionPercentCaption)
#define PAL_SCREEN_ADJUST_MIN_X 438.0f
#define PAL_SCREEN_ADJUST_MAX_X 874.0f
#define PAL_SCREEN_ADJUST_MIN_Y 15.0f
#define PAL_SCREEN_ADJUST_MAX_Y 129.0f
// The button hint's texts (PAL text ids).
#define PAL_TEXT_HINT_ERASE 157       // "Square: Erase Game"
#define PAL_TEXT_HINT_NEW 158         // "Cross: New Game"
#define PAL_TEXT_HINT_LOAD 159        // "Cross: Load Game"
#define PAL_TEXT_HINT_OVERWRITE 160   // "Cross: Overwrite Game / Square: Erase Game"
#define PAL_TEXT_HINT_SAVE 161        // "Cross: Save Game"
// Slot 4 (handlePad): the menu's input each frame while it is on top of the element stack, as
// US's.
void UpdatePauseMenu(PalPauseMenu* self)
{
    PalMenuPage* row = &((PalMenuPage*)g_pauseMenuPages)[self->page];

    // The counter captions show on the main page, except in seven special levels (the races,
    // the restartable levels and others with counters of their own).
    s32 showCounters = 0;
    switch (LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex)) {
    case LEVEL_KEY_PAIR_EXIT:
    case LEVEL_KEY_RACE_A:
    case LEVEL_KEY(3, 4):
    case LEVEL_KEY(3, 7):
    case LEVEL_KEY_RACE_B:
    case LEVEL_KEY(5, 2):
    case LEVEL_KEY(5, 4):
        break;
    default:
        showCounters = self->page == PAUSE_MENU_PAGE_PAUSED;
        break;
    }
    if (showCounters) {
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
    // The completion percent shows on the main, save and load pages.
    switch (self->page) {
    case PAUSE_MENU_PAGE_PAUSED:
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME:
        PAL_COMPLETION_CAPTION->own = ComputeCompletionPercent(g_saveData);
        PAL_COMPLETION_CAPTION->target = &PAL_COMPLETION_CAPTION->own;
        g_completionPercentCaption.vt->show(&g_completionPercentCaption);
        break;
    default:
        g_completionPercentCaption.vt->hide(&g_completionPercentCaption);
        break;
    }
    // Keep the page's voice line streaming.
    if (self->sound != 0) {
        if (CheckStreamVoicePending() != 0) {
            PollIopCommands();
        }
        self->sound = HasStreamVoice();
    }
    // Moving the cursor works at once; the buttons wait until the box has been shown 0.1 seconds.
    s32 buttonsReady = 1;
    if (self->queued != 0 || self->mode != SCREEN_ELEMENT_MODE_SHOWN || !(0.1f < g_elapsedTime - self->since)) {
        buttonsReady = 0;
    }
    PadRecord* pad = &g_padRecord;
    s32 step;
    if (row->count == 0) {
        step = 0;
    } else if (row->vertical != 0) {
        step = GetPadVerticalStep(pad);
    } else {
        step = GetPadHorizontalStep(pad);
    }
    // The cursor wraps around the page's items.
    if (step > 0) {
        self->cursor = (self->cursor + 1) % row->count;
        StartSoundEffect(SOUND_MENU_MOVE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    if (step < 0) {
        self->cursor = (self->cursor + row->count - 1) % row->count;
        StartSoundEffect(SOUND_MENU_MOVE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    if (!buttonsReady) {
        return;
    }
    // Triangle or Start cancels, Square erases the slot under the cursor, Cross accepts.
    if (pad->flags & (PAD_BUTTON_START | PAD_BUTTON_TRIANGLE)) {
        ClearPadPressedBits(&g_padRecord, PAD_BUTTON_START | PAD_BUTTON_TRIANGLE);
        CancelPauseMenuPage(self);
        return;
    }
    if (pad->flags & PAD_BUTTON_SQUARE) {
        ClearPadPressedBits(&g_padRecord, PAD_BUTTON_SQUARE);
        if (self->page == PAUSE_MENU_PAGE_SAVE_GAME || self->page == PAUSE_MENU_PAGE_NEW_GAME) {
            CardSlot* slot = &D_eu_00255538[row->items[self->cursor]];
            if (slot->totalTime != 0.0f) {
                g_cardSlotInAction = slot;
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CONFIRM_ERASE);
            }
        }
        return;
    }
    if (pad->flags & PAD_BUTTON_CROSS) {
        ClearPadPressedBits(&g_padRecord, PAD_BUTTON_CROSS);
        ActivatePauseMenuSelection(self);
        return;
    }
    // What each page does every frame.
    switch (self->page) {
    // Screen position: the d-pad's pressure moves the picture, clamped, in both DISPLAY registers
    // (DY kept even).
    case PAUSE_MENU_PAGE_SCREEN_POSITION: {
        f32 right = GetPadButtonAnalog(pad, PAD_PRESSURE_RIGHT);
        f32 moveX = right - GetPadButtonAnalog(pad, PAD_PRESSURE_LEFT);
        f32 down = GetPadButtonAnalog(pad, PAD_PRESSURE_DOWN);
        f32 moveY = down - GetPadButtonAnalog(pad, PAD_PRESSURE_UP);
        if (moveX == 0.0f && moveY == 0.0f) {
            return;
        }
        D_eu_0026BB30 = ClampHelper::Of(D_eu_0026BB30 + moveX * g_screenAdjustRateX, PAL_SCREEN_ADJUST_MIN_X, PAL_SCREEN_ADJUST_MAX_X);
        f32 newY = ClampHelper::Of(D_eu_0026BB34 + moveY * g_screenAdjustRateY.verticalRate, PAL_SCREEN_ADJUST_MIN_Y, PAL_SCREEN_ADJUST_MAX_Y);
        D_eu_0026BB34 = newY;
        {
            DisplayPositionRegs* regs = &g_displayRegisters;
            s32 x = ConvertFloatToU32(D_eu_0026BB30);
            DisplayReg64 displayB = regs->displayRegB;
            DisplayReg32 displayA = regs->displayRegA;
            displayB.x = x;
            displayA.x = x;
            regs->displayRegB = displayB;
            regs->displayRegA = displayA;
            s32 y = ConvertFloatToU32(newY);
            displayB.y = y & ~1;
            displayA.y = y & 0x7FE;
            regs->displayRegB = displayB;
            regs->displayRegA = displayA;
        }
        break;
    }
    // Save, new and load game: close when the card goes; the hint names what Cross and Square do.
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_NEW_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME:
        if (g_memoryCard.displayMode != MEMORY_CARD_DISPLAY_REPORT) {
            CancelPauseMenuPage(self);
            return;
        } else {
            s32 choice = row->items[self->cursor];
            if ((u32)(choice - PAUSE_MENU_CHOICE_SAVE_SLOT_0) < ARRAY_COUNT(g_memoryCard.slots)) {
                CardSlot* slot = &D_eu_00255538[choice];
                if (self->page == PAUSE_MENU_PAGE_NEW_GAME) {
                    if (slot->totalTime != 0.0f) {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(PAL_TEXT_HINT_ERASE));
                    } else {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(PAL_TEXT_HINT_NEW));
                    }
                } else if (self->page == PAUSE_MENU_PAGE_LOAD_GAME) {
                    if (slot->totalTime != 0.0f) {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(PAL_TEXT_HINT_LOAD));
                    } else {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(PAL_TEXT_HINT_NEW));
                    }
                } else {
                    if (slot->totalTime != 0.0f) {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(PAL_TEXT_HINT_OVERWRITE));
                    } else {
                        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry(PAL_TEXT_HINT_SAVE));
                    }
                }
                g_buttonHintElement.vt->show(&g_buttonHintElement);
            } else {
                g_buttonHintElement.vt->hide(&g_buttonHintElement);
            }
        }
        break;
    case PAUSE_MENU_PAGE_CONFIRM_ERASE:
        if (g_memoryCard.displayMode != MEMORY_CARD_DISPLAY_REPORT) {
            CancelPauseMenuPage(self);
        }
        break;
    // The autosave notice: find the save icon's glyph code ("&" and the font mark of either
    // table) in the 16-bit title and keep its glyph cycling.
    case PAUSE_MENU_PAGE_AUTOSAVE_NOTICE: {
        u16* scan;
        s32 found;
        if (g_memoryCard.displayMode != MEMORY_CARD_DISPLAY_REPORT) {
            CancelPauseMenuPage(self);
        }
        found = 0;
        scan = (u16*)GetTextTableEntry(row->title);
        for (;;) {
            u16 c = scan[0];
            u16 next;
            if (c == 0) {
                break;
            }
            next = scan[1];
            if (next == 0) {
                break;
            }
            if (c == '&' && (next == D_eu_00263558[1] || next == D_eu_00263550[1])) {
                found = 1;
                break;
            }
            scan++;
        }
        if (found) {
            scan[2] = GetCyclingGlyph();
        }
        break;
    }
    // The card notices close themselves once the card's save slots are read.
    case PAUSE_MENU_PAGE_NO_MEMORY_CARD:
    case PAUSE_MENU_PAGE_CARD_UNFORMATTED:
    case PAUSE_MENU_PAGE_NO_SAVE_FILE:
    case PAUSE_MENU_PAGE_CARD_FULL:
    case PAUSE_MENU_PAGE_INSERT_CARD_WITH_SAVE:
        if (g_memoryCard.state == MEMORY_CARD_STATE_SLOTS_LOADED) {
            SetPauseMenuLayerPage((PalPauseMenu*)&g_pauseMenuElement, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        }
        break;
    // Formatting, creating the save file, saving and erasing wait for the background job, then
    // show the next step or the error.
    case PAUSE_MENU_PAGE_FORMATTING: {
        if (IsBackgroundJobRunning(&g_backgroundJob) == 0) {
            if (g_backgroundJob.result == 0) {
                StartBackgroundJob(&g_backgroundJob, (void*)CreateMemoryCardSaveFiles, &g_memoryCard);
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CREATING_SAVE_FILE);
            } else {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_FORMAT_FAILED);
            }
        }
        break;
    }
    case PAUSE_MENU_PAGE_CREATING_SAVE_FILE: {
        if (IsBackgroundJobRunning(&g_backgroundJob) == 0) {
            if (g_backgroundJob.result == 0) {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
            } else {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CREATE_FAILED);
            }
        }
        break;
    }
    case PAUSE_MENU_PAGE_SAVING: {
        if (IsBackgroundJobRunning(&g_backgroundJob) == 0) {
            if (g_backgroundJob.result == 0) {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
                // Save and Quit: leave once saved.
                if (self->stage == PAUSE_MENU_PAGE_CONFIRM_QUIT) {
                    StartPauseMenuExitFade();
                }
            } else {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_SAVE_FAILED);
            }
        }
        break;
    }
    case PAUSE_MENU_PAGE_ERASING: {
        if (IsBackgroundJobRunning(&g_backgroundJob) == 0) {
            g_cardSlotInAction = 0;
            if (g_backgroundJob.result == 0) {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
            } else {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_SAVE_FAILED);
            }
        }
        break;
    }
    }
}
