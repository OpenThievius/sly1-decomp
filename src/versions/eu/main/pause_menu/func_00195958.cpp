// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: menu fields 0x310 further on, menu 15 joins the closing group, a per-language title string, and two new menus (33, 34); the entry table sits at 0x255538, which the tools cannot pair with US's g_cardSlots.
extern u8 D_eu_00249050[][32];
extern s32 D_eu_00263710;
extern s32 D_eu_00263624;
extern CardSlot D_eu_00255538[];

void PushStackElement(ElementStack* self, ScreenElement* node);
void SelectLanguage(s32 a);

// Carries out the highlighted choice of the page on view (Cross), as US's, with PAL's language
// page and its page 34.
void ActivatePauseMenuSelection(PalPauseMenu* self)
{
    s32 sel = g_pauseMenuPages[self->page].items ? g_pauseMenuPages[self->page].items[self->cursor] : -1;
    if (sel == 0x11) {
        CancelPauseMenuPage(self);
        return;
    }
    switch (self->page) {
    // Paused: return, map, restart race, sprint or level, exit, quit, options, controls.
    case 0:
        switch (sel) {
        case 3:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            return;
        case 4: {
            PalWarpPageList* s = (PalWarpPageList*)&g_mapScreenList;
            if (s->current != 0) {
                SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
                PushStackElement(&g_elementStack, (ScreenElement*)s);
                return;
            }
            StartSoundEffect(0x7B, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            return;
        }
        case 18: {
            s32 v;
            StateWalker* race = FindRaceStateWalker();
            void* racer = GetActiveSwitchedCollider();
            if (race != 0 && racer != 0 && IsObjectOfKind((BaseObject*)racer, 0x19) != 0) {
                GetStateWalkerCurrentKey(race, &v);
                if (v < 0x431) {
                    if (v >= 0x42F) {
                        RecordPathFollowerProgress((PathFollower*)racer);
                        TeleportStateWalker(race, 0x42E);
                    }
                }
            }
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            return;
        }
        case 19:
        case 20:
            ExitLevelFromPauseMenu((PauseMenu*)self, 1, 1);
            return;
        case 21:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            BeginLevelExit(1, SCREEN_FADE_STYLE_MAP);
            return;
        case 22:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            StartLevelFade((IdentityKey*)D_eu_00249050[D_eu_00263710], -1, SCREEN_FADE_STYLE_MAP);
            return;
        case 9:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_CONFIRM_QUIT);
            return;
        case 5:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_OPTIONS);
            return;
        case 23:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_CONTROLS);
            return;
        }
        return;
    // Options: the card pages and the toggles, rebuilt in place so the cursor stays.
    case 23:
        switch (sel) {
        case 6:
            SetMemoryCardDisplayMode(&g_memoryCard, 1);
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NEW_GAME);
            return;
        case 7:
            SetMemoryCardDisplayMode(&g_memoryCard, 1);
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_LOAD_GAME);
            return;
        case 8:
            SetMemoryCardDisplayMode(&g_memoryCard, 1);
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_SAVE_GAME);
            return;
        case 13:
            TogglePadPatternSetting(g_saveData);
            {
                s32 keep;
                keep = self->cursor;
                BuildPauseMenuPage(self);
                self->cursor = keep;
            }
            return;
        case 15: {
            GameProgress* g = g_saveData;
            g->optionBits ^= 0x80;
            SilenceVolumeChannel3(g->optionBits & 0x80);
            {
                s32 keep;
                keep = self->cursor;
                BuildPauseMenuPage(self);
                self->cursor = keep;
            }
            return;
        }
        case 16: {
            GameProgress* g = g_saveData;
            g->optionBits ^= 0x40;
            ApplySoundOptionFlag(g->optionBits & 0x40);
            {
                s32 keep;
                keep = self->cursor;
                BuildPauseMenuPage(self);
                self->cursor = keep;
            }
            return;
        }
        case 14:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_SCREEN_POSITION);
            return;
        case 23:
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_CONTROLS);
            return;
        }
        return;
    // Sprint beaten: play the goal movie once every goal is done, else leave to the map.
    case 27:
        if ((ComputeCompletedGoals() & LEVEL_FLAG_SPRINT) != 0) {
            FadeOutToGoalMovie(LEVEL_FLAG_SPRINT);
            return;
        }
        ExitLevelFromPauseMenu((PauseMenu*)self, 0, 2);
        return;
    // Game over and the sprint's "try again" pages: Yes (0) restarts the level, No leaves it.
    case 1:
    case 26:
    case 28:
    case 29:
    case 30:
        ExitLevelFromPauseMenu((PauseMenu*)self, (u32)sel < 1, 1);
        return;
    // The race's "try again": the race walker goes on to the state for Yes (0x434) or No (0x435).
    case 25: {
        s32 a = self->walker;
        self->walker = 0;
        SetStateWalkerTarget((StateWalker*)a, sel == 0 ? 0x434 : 0x435);
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
        return;
    }
    // Really quit: save first (after the autosave notice the first time) when a slot is in use.
    case 2:
        if (sel == 0) {
            MemoryCard* b = &g_memoryCard;
            if (b->saveSlot != 0) {
                self->stage = 2;
                if ((g_saveData->optionBits & 0x100) == 0) {
                    SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
                } else {
                    SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_SAVING);
                    StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, b);
                }
            } else {
                StartPauseMenuExitFade();
            }
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            return;
        }
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
        return;
    // Controls: the three up/down inversions.
    case 31:
        switch (sel) {
        case 0x18: {
            g_saveData->optionBits ^= 0x200;
            s32 keep = self->cursor;
            BuildPauseMenuPage(self);
            self->cursor = keep;
            return;
        }
        case 0x19: {
            g_saveData->optionBits ^= 0x400;
            s32 keep = self->cursor;
            BuildPauseMenuPage(self);
            self->cursor = keep;
            return;
        }
        case 0x1A: {
            g_saveData->optionBits ^= 0x800;
            s32 keep = self->cursor;
            BuildPauseMenuPage(self);
            self->cursor = keep;
            return;
        }
        }
        return;
    // Language page: a language choice switches the language and reloads through level info 3.
    case 33:
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
        if (sel >= 0x22) {
            break;
        }
        if (sel < 0x1B) {
            return;
        }
        SelectLanguage(sel - 0x1B);
        StartLevelFade((IdentityKey*)(LookupLevelInfo(3)), 0x1BE, SCREEN_FADE_STYLE_SLOW);
        return;
    case 34:
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
        D_eu_00263624 = 1;
        return;
    // Overwrite? Yes saves to the picked slot.
    case 14:
        if (sel == 0) {
            goto c6030;
        }
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
        return;
    // Unformatted card, no save file: Yes formats or creates it; No, like the notices, closes
    // the card dialogue and goes back to options from the save, new and load pages.
    case 4:
        if (sel == 0) {
            StartBackgroundJob(&g_backgroundJob, (void*)RunMemoryCardFormatJob, &g_memoryCard);
            SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_FORMATTING);
            return;
        }
        goto c5EC0;
    case 7:
        if (sel == 0) {
            StartBackgroundJob(&g_backgroundJob, (void*)CreateMemoryCardSaveFiles, &g_memoryCard);
            SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_CREATING_SAVE_FILE);
            return;
        }
        goto c5EC0;
    case 3:
    case 6:
    case 9:
    case 10:
    case 15:
    case 21:
    case 32:
    c5EC0: {
        s32 v;
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
        SetMemoryCardDisplayMode(&g_memoryCard, 2);
        v = self->want[0];
        if (v == 0xB) {
            goto c5F08;
        }
        if (v < 0xB) {
            return;
        }
        if (v >= 0x12) {
            return;
        }
        if (v < 0x10) {
            return;
        }
    }
    case 24:
    c5F08:
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_OPTIONS);
        return;
    // New game: only a free slot starts one there.
    case 16: {
        CardSlot* e = &D_eu_00255538[sel];
        if (e->totalTime == 0.0f) {
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            g_memoryCard.saveSlot = e;
            ApplyMemoryCardImage(&g_memoryCard);
            ResumeAtSavedLevel();
            return;
        }
        StartSoundEffect(0x7B, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    case 17:
        SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
        g_memoryCard.saveSlot = &D_eu_00255538[sel];
        ApplyMemoryCardImage(&g_memoryCard);
        ResumeAtSavedLevel();
        return;
    // Save game: a free slot saves at once, a used one asks to overwrite.
    case 11: {
        CardSlot* e;
        u32 p;
        p = sel * sizeof(CardSlot);
        p += (u32)D_eu_00255538;
        e = (CardSlot*)p;
        g_memoryCard.pickedSlot = e;
        if (e->totalTime == 0.0f) {
        c6030:
            MemoryCard* b;
            b = &g_memoryCard;
            b->saveSlot = b->pickedSlot;
            self->stage = 0xB;
            if ((g_saveData->optionBits & 0x100) == 0) {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
            } else {
                SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_SAVING);
                StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, b);
            }
            SetPauseMenuLayerPage(self, 0, PAUSE_MENU_PAGE_NONE);
            return;
        }
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_CONFIRM_OVERWRITE);
        return;
    }
    // Erase? Yes erases the slot.
    case 18:
        if (sel == 0) {
            StartBackgroundJob(&g_backgroundJob, (void*)WriteSelectedMemoryCardSlot, &g_memoryCard);
            SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_ERASING);
            return;
        }
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
        return;
    case 13:
        SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
        return;
    // The autosave notice is seen: save now, for whichever action asked.
    case 20: {
        g_saveData->optionBits |= 0x100;
        s32 v = self->stage;
        switch (v) {
        case 2:
        case 0xB:
            SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_SAVING);
            break;
        case -1:
            SetPauseMenuLayerPage(self, 1, PAUSE_MENU_PAGE_NONE);
            g_cyclingGlyphElement.vt->show(&g_cyclingGlyphElement);
            break;
        }
        StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, &g_memoryCard);
        return;
    }
    }
}
