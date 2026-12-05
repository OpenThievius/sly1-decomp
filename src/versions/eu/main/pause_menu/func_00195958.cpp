// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: menu fields 0x310 further on, menu 15 joins the closing group, a per-language title string, and two new menus (33, 34); the entry table sits at 0x255538, which the tools cannot pair with US's g_cardSlots.
extern u8 D_eu_00249050[][32];
extern s32 D_eu_00263710;
extern s32 D_eu_00263624;
#define PAL_PAUSE_MENU_PAGE_LANGUAGE 0x21 // PAL's own page: the languages, then "Back"
#define PAL_LANGUAGE_CHOICE_COUNT 7 // the language choices that follow US's choices [inference]
extern CardSlot D_eu_00255538[];

void PushStackElement(ElementStack* self, ScreenElement* node);
void SelectLanguage(s32 a);

// Carries out the highlighted choice of the page on view, as US's, with PAL's language page and
// its page 34; the "save failed" notice closes like the others.
void ActivatePauseMenuSelection(PalPauseMenu* self)
{
    s32 choice = g_pauseMenuPages[self->page].items ? g_pauseMenuPages[self->page].items[self->cursor] : -1;
    if (choice == PAUSE_MENU_CHOICE_BACK) {
        CancelPauseMenuPage(self);
        return;
    }
    switch (self->page) {
    case PAUSE_MENU_PAGE_PAUSED:
        switch (choice) {
        case PAUSE_MENU_CHOICE_RETURN_TO_GAME:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            return;
        // The map opens over the game once a map page exists.
        case PAUSE_MENU_CHOICE_VIEW_MAP: {
            PalWarpPageList* map = (PalWarpPageList*)&g_mapScreenList;
            if (map->current != 0) {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
                PushStackElement(&g_elementStack, (ScreenElement*)map);
                return;
            }
            StartSoundEffect(SOUND_MENU_REFUSE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            return;
        }
        // While the race is on, the vehicle goes back to its last progress point and the race
        // walker back to the start.
        case PAUSE_MENU_CHOICE_RESTART_RACE: {
            s32 raceKey;
            StateWalker* race = FindRaceStateWalker();
            void* vehicle = GetActiveSwitchedCollider();
            if (race != 0 && vehicle != 0 && IsObjectOfKind((BaseObject*)vehicle, CLASS_PATH_FOLLOWER) != 0) {
                GetStateWalkerCurrentKey(race, &raceKey);
                // Racing or rival finished; nested so (one && in either order compares differently).
                if (raceKey < RACE_KEY_LOST) {
                    if (raceKey >= RACE_KEY_RACING) {
                        RecordPathFollowerProgress((PathFollower*)vehicle);
                        TeleportStateWalker(race, RACE_KEY_START);
                    }
                }
            }
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            return;
        }
        case PAUSE_MENU_CHOICE_RESTART_SPRINT:
        case PAUSE_MENU_CHOICE_RESTART_LEVEL:
            ExitLevelFromPauseMenu((PauseMenu*)self, 1, SCREEN_FADE_STYLE_SLOW);
            return;
        case PAUSE_MENU_CHOICE_EXIT_LEVEL:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            BeginLevelExit(1, SCREEN_FADE_STYLE_MAP);
            return;
        case PAUSE_MENU_CHOICE_EXIT_TO_HIDEOUT:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            StartLevelFade((IdentityKey*)D_eu_00249050[D_eu_00263710], -1, SCREEN_FADE_STYLE_MAP);
            return;
        case PAUSE_MENU_CHOICE_QUIT:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_CONFIRM_QUIT);
            return;
        case PAUSE_MENU_CHOICE_OPTIONS:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
            return;
        case PAUSE_MENU_CHOICE_CONTROLS:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_CONTROLS);
            return;
        }
        return;
    // Options: the card pages (which start reporting the card's state) and the toggles.
    case PAUSE_MENU_PAGE_OPTIONS:
        switch (choice) {
        case PAUSE_MENU_CHOICE_NEW_GAME:
            SetMemoryCardDisplayMode(&g_memoryCard, MEMORY_CARD_DISPLAY_REPORT);
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NEW_GAME);
            return;
        case PAUSE_MENU_CHOICE_LOAD_GAME:
            SetMemoryCardDisplayMode(&g_memoryCard, MEMORY_CARD_DISPLAY_REPORT);
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_LOAD_GAME);
            return;
        case PAUSE_MENU_CHOICE_SAVE_GAME:
            SetMemoryCardDisplayMode(&g_memoryCard, MEMORY_CARD_DISPLAY_REPORT);
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_SAVE_GAME);
            return;
        case PAUSE_MENU_CHOICE_VIBRATION:
            TogglePadPatternSetting(g_saveData);
            RebuildPauseMenuPageInPlace::Do(self);
            return;
        case PAUSE_MENU_CHOICE_MUSIC: {
            GameProgress* save = g_saveData;
            save->optionBits ^= GAME_OPTION_MUSIC_OFF;
            SilenceVolumeChannel3(save->optionBits & GAME_OPTION_MUSIC_OFF);
            RebuildPauseMenuPageInPlace::Do(self);
            return;
        }
        case PAUSE_MENU_CHOICE_SPEAKERS: {
            GameProgress* save = g_saveData;
            save->optionBits ^= GAME_OPTION_SPEAKERS_MONO;
            ApplySoundOptionFlag(save->optionBits & GAME_OPTION_SPEAKERS_MONO);
            RebuildPauseMenuPageInPlace::Do(self);
            return;
        }
        case PAUSE_MENU_CHOICE_CENTER_SCREEN:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_SCREEN_POSITION);
            return;
        case PAUSE_MENU_CHOICE_CONTROLS:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_CONTROLS);
            return;
        }
        return;
    // Sprint beaten: play the goal movie once every goal is done, else leave to the map.
    case PAUSE_MENU_PAGE_SPRINT_BEATEN:
        if ((ComputeCompletedGoals() & LEVEL_FLAG_SPRINT) != 0) {
            FadeOutToGoalMovie(LEVEL_FLAG_SPRINT);
            return;
        }
        ExitLevelFromPauseMenu((PauseMenu*)self, 0, SCREEN_FADE_STYLE_MAP);
        return;
    // Game over and the sprint's "try again" pages: Yes restarts the level, No leaves it.
    case PAUSE_MENU_PAGE_GAME_OVER:
    case PAUSE_MENU_PAGE_TRY_AGAIN_2:
    case PAUSE_MENU_PAGE_SPRINT_TIME_EXPIRED:
    case PAUSE_MENU_PAGE_SPRINT_NEW_BEST:
    case PAUSE_MENU_PAGE_SPRINT_NOT_BEST:
        ExitLevelFromPauseMenu((PauseMenu*)self, choice == PAUSE_MENU_CHOICE_YES, SCREEN_FADE_STYLE_SLOW);
        return;
    // The race's "try again": the walker that opened the page goes on to Yes's or No's key.
    case PAUSE_MENU_PAGE_TRY_AGAIN: {
        s32 walker = self->walker;
        self->walker = 0;
        SetStateWalkerTarget((StateWalker*)walker, choice == PAUSE_MENU_CHOICE_YES ? RACE_KEY_RETRY : RACE_KEY_GIVE_UP);
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        return;
    }
    // Really quit: save first (after the autosave notice the first time) when a slot is in use;
    // the save's end (UpdatePauseMenu) then fades out to the title.
    case PAUSE_MENU_PAGE_CONFIRM_QUIT:
        if (choice == PAUSE_MENU_CHOICE_YES) {
            MemoryCard* card = &g_memoryCard;
            if (card->saveSlot != 0) {
                self->stage = PAUSE_MENU_PAGE_CONFIRM_QUIT;
                if ((g_saveData->optionBits & GAME_OPTION_AUTOSAVE_NOTICE_SEEN) == 0) {
                    SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
                } else {
                    SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_SAVING);
                    StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, card);
                }
            } else {
                StartPauseMenuExitFade();
            }
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            return;
        }
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        return;
    // Controls: the three up/down inversions.
    case PAUSE_MENU_PAGE_CONTROLS:
        switch (choice) {
        case PAUSE_MENU_CHOICE_LOOK_CONTROL:
            g_saveData->optionBits ^= GAME_OPTION_INVERT_LOOK;
            RebuildPauseMenuPageInPlace::Do(self);
            return;
        case PAUSE_MENU_CHOICE_TURRET_CONTROL:
            g_saveData->optionBits ^= GAME_OPTION_INVERT_TURRET;
            RebuildPauseMenuPageInPlace::Do(self);
            return;
        case PAUSE_MENU_CHOICE_JET_PACK_CONTROL:
            g_saveData->optionBits ^= GAME_OPTION_INVERT_JET_PACK;
            RebuildPauseMenuPageInPlace::Do(self);
            return;
        }
        return;
    // PAL's language page: a language choice (numbered after US's choices) switches the language
    // and reloads through level info 3.
    case PAL_PAUSE_MENU_PAGE_LANGUAGE:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        if (choice >= PAUSE_MENU_CHOICE_COUNT + PAL_LANGUAGE_CHOICE_COUNT) {
            break;
        }
        if (choice < PAUSE_MENU_CHOICE_COUNT) {
            return;
        }
        SelectLanguage(choice - PAUSE_MENU_CHOICE_COUNT);
        StartLevelFade((IdentityKey*)(LookupLevelInfo(3)), 0x1BE, SCREEN_FADE_STYLE_SLOW);
        return;
    // PAL's page 34: closes and sets D_eu_00263624 (what that flag gates is not known).
    case 34:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        D_eu_00263624 = 1;
        return;
    // Overwrite? Yes saves to the picked slot. Retail shares that code with the save page's: an
    // inline helper used twice duplicated it, so the goto stays.
    case PAUSE_MENU_PAGE_CONFIRM_OVERWRITE:
        if (choice == PAUSE_MENU_CHOICE_YES) {
            goto saveToPickedSlot;
        }
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        return;
    // Unformatted card, no save file: Yes formats it or creates the file; No, like the notices,
    // closes the card dialog (a goto into the shared code: one merged case testing the page
    // compiled differently).
    case PAUSE_MENU_PAGE_CARD_UNFORMATTED:
        if (choice == PAUSE_MENU_CHOICE_YES) {
            StartBackgroundJob(&g_backgroundJob, (void*)RunMemoryCardFormatJob, &g_memoryCard);
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_FORMATTING);
            return;
        }
        goto closeCardDialog;
    case PAUSE_MENU_PAGE_NO_SAVE_FILE:
        if (choice == PAUSE_MENU_CHOICE_YES) {
            StartBackgroundJob(&g_backgroundJob, (void*)CreateMemoryCardSaveFiles, &g_memoryCard);
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CREATING_SAVE_FILE);
            return;
        }
        goto closeCardDialog;
    // The notices: close the card dialog and stop reporting; from the save, new and load
    // pages, which need the card, go back to options.
    case PAUSE_MENU_PAGE_NO_MEMORY_CARD:
    case PAUSE_MENU_PAGE_FORMAT_FAILED:
    case PAUSE_MENU_PAGE_CREATE_FAILED:
    case PAUSE_MENU_PAGE_CARD_FULL:
    case PAUSE_MENU_PAGE_SAVE_FAILED:
    case PAUSE_MENU_PAGE_CARD_REMOVED:
    case PAUSE_MENU_PAGE_INSERT_CARD_WITH_SAVE:
    closeCardDialog: {
        s32 menuPage;
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        SetMemoryCardDisplayMode(&g_memoryCard, MEMORY_CARD_DISPLAY_DISMISSED);
        menuPage = self->want[PAUSE_MENU_LAYER_MENU];
        switch (menuPage) {
        case PAUSE_MENU_PAGE_SAVE_GAME:
        case PAUSE_MENU_PAGE_NEW_GAME:
        case PAUSE_MENU_PAGE_LOAD_GAME:
            break;
        default:
            return;
        }
    }
    // Screen position accepted (the picture stays where it was moved).
    case PAUSE_MENU_PAGE_SCREEN_POSITION:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_OPTIONS);
        return;
    // New game: only a free slot starts one there.
    case PAUSE_MENU_PAGE_NEW_GAME: {
        CardSlot* slot = &D_eu_00255538[choice];
        if (slot->totalTime == 0.0f) {
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            g_memoryCard.saveSlot = slot;
            ApplyMemoryCardImage(&g_memoryCard);
            ResumeAtSavedLevel();
            return;
        }
        StartSoundEffect(SOUND_MENU_REFUSE, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        return;
    }
    case PAUSE_MENU_PAGE_LOAD_GAME:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
        g_memoryCard.saveSlot = &D_eu_00255538[choice];
        ApplyMemoryCardImage(&g_memoryCard);
        ResumeAtSavedLevel();
        return;
    // Save game: a free slot saves at once, a used one asks to overwrite.
    case PAUSE_MENU_PAGE_SAVE_GAME: {
        CardSlot* slot;
        u32 address;
        // &D_eu_00255538[choice] spelt as an address sum: the plain index schedules the store differently.
        address = choice * sizeof(CardSlot);
        address += (u32)D_eu_00255538;
        slot = (CardSlot*)address;
        g_memoryCard.pickedSlot = slot;
        if (slot->totalTime == 0.0f) {
        saveToPickedSlot:
            MemoryCard* card;
            card = &g_memoryCard;
            card->saveSlot = card->pickedSlot;
            self->stage = PAUSE_MENU_PAGE_SAVE_GAME;
            if ((g_saveData->optionBits & GAME_OPTION_AUTOSAVE_NOTICE_SEEN) == 0) {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_AUTOSAVE_NOTICE);
            } else {
                SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_SAVING);
                StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, card);
            }
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_NONE);
            return;
        }
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_CONFIRM_OVERWRITE);
        return;
    }
    // Erase? Yes erases the slot.
    case PAUSE_MENU_PAGE_CONFIRM_ERASE:
        if (choice == PAUSE_MENU_CHOICE_YES) {
            StartBackgroundJob(&g_backgroundJob, (void*)WriteSelectedMemoryCardSlot, &g_memoryCard);
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_ERASING);
            return;
        }
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        return;
    case PAUSE_MENU_PAGE_GAME_SAVED:
        SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
        return;
    // The autosave notice is seen: save now, for whichever page asked (`stage`; none for the
    // memory card's own autosave, which shows the saving icon instead of the page).
    case PAUSE_MENU_PAGE_AUTOSAVE_NOTICE: {
        g_saveData->optionBits |= GAME_OPTION_AUTOSAVE_NOTICE_SEEN;
        s32 askedBy = self->stage;
        switch (askedBy) {
        case PAUSE_MENU_PAGE_CONFIRM_QUIT:
        case PAUSE_MENU_PAGE_SAVE_GAME:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_SAVING);
            break;
        case PAUSE_MENU_PAGE_NONE:
            SetPauseMenuLayerPage(self, PAUSE_MENU_LAYER_CARD_DIALOG, PAUSE_MENU_PAGE_NONE);
            g_cyclingGlyphElement.vt->show(&g_cyclingGlyphElement);
            break;
        }
        StartBackgroundJob(&g_backgroundJob, (void*)SaveGameToMemoryCardSlot, &g_memoryCard);
        return;
    }
    }
}
