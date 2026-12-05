// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the page and the cursor at 0x570 and 0x574, titles and labels as text ids (rows of
// D_eu_0026B308 by item, MenuChoiceTexts of the file's PAL GetMenuChoiceLabel), a language page (0x21) listing D_eu_002636D8, the cursor of that page
// from D_eu_00263710, no labels written ahead and no sound for page 20, and the title measured
// into the element's line record (0x408).
// A page of the pause menu in PAL (g_pauseMenuPages): US MenuPage with its title a text id.
struct PalMenuPage { s32 title; f32 titleScale; f32 itemScale; s32 vertical; s32 count; s32* items; };
extern s32 D_eu_002636EC;   // how many languages the language page offers
extern s32 D_eu_002636D8[]; // those languages
extern s32 D_eu_00263710;   // the language picked
#define PAL_PAUSE_MENU_PAGE_LANGUAGE 0x21 // PAL's own page: the languages, then "Back"
PalTextReader* InitTextReaderFromTextTable(PalTextReader* out, s32 id, Font* font, s32 zero);
void BreakTextIntoLines(PalTextReader* buf, f32 w, PalTextLines* out);
f32 SumTextWidth(PalTextReader* buf);
PalTextReader* InitWideTextReader(PalTextReader* out, void* text, Font* font, s32 zero);
void* GetMenuChoiceLabel(s32 page, s32 index);
void SetScreenElementSize(PalPauseMenu* self, f32 w, f32 h);
// PAL's own definitions of the directory, on its layout.
void BuildPauseMenuPage(PalPauseMenu* self);
void InitPauseMenu(PalPauseMenu* self);
void ChangePauseMenuPage(PalPauseMenu* self, s32 from, s32 to);
void SetPauseMenuOpen(PalPauseMenu* self, s32 mode);
void UpdatePauseMenu(PalPauseMenu* self);
void SetPauseMenuLayerPage(PalPauseMenu* self, s32 idx, s32 value);
void SetPauseMenuMode(PalPauseMenu* self, s32 v);
void ShowPauseMenu(PalPauseMenu* self);
void HidePauseMenu(PalPauseMenu* self);
void SetPauseMenuPage(PalPauseMenu* self, s32 v);
void ActivatePauseMenuSelection(PalPauseMenu* self);
void CancelPauseMenuPage(PalPauseMenu* self);

// PAL's BuildPauseMenuPage: as US's, with the language page and its labels from the text table.
void BuildPauseMenuPage(PalPauseMenu* self)
{
    s32 page = self->page;
    PalMenuPage* row = &((PalMenuPage*)g_pauseMenuPages)[page];
    // The main and options pages hold only the choices the current game allows, as in US.
    switch (page) {
    case PAUSE_MENU_PAGE_PAUSED:
        row->count = 0;
        for (u32 i = 0; i < ARRAY_COUNT(g_pauseMenuCandidates); i++) {
            s32 choice = g_pauseMenuCandidates[i];
            s32 show = 1;
            switch (choice) {
            case PAUSE_MENU_CHOICE_VIEW_MAP:
                if (g_currentWarpPage == 0) {
                    show = 0;
                }
                break;
            case PAUSE_MENU_CHOICE_OPTIONS:
                show = 1;
                break;
            case PAUSE_MENU_CHOICE_RESTART_RACE: {
                s32 levelKey = LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex);
                if (levelKey != LEVEL_KEY_RACE_A && levelKey != LEVEL_KEY_RACE_B) {
                    show = 0;
                    break;
                }
                show = 0;
                StateWalker* walker = FindRaceStateWalker();
                if (walker != 0) {
                    s32 raceState;
                    GetStateWalkerCurrentKey(walker, &raceState);
                    if (raceState < RACE_KEY_LOST) {
                        show = raceState >= RACE_KEY_RACING;
                    }
                }
                break;
            }
            case PAUSE_MENU_CHOICE_RESTART_SPRINT:
                show = g_timerCaptionState == SPRINT_CAPTION_STATE_RUNNING;
                break;
            case PAUSE_MENU_CHOICE_RESTART_LEVEL: {
                s32 levelKey = LEVEL_KEY(g_saveData->episodeIndex, g_saveData->levelIndex);
                show = 0;
                if (levelKey == LEVEL_KEY(3, 4) || levelKey == LEVEL_KEY(3, 7) || levelKey == LEVEL_KEY(5, 2)) {
                    show = 1;
                }
                break;
            }
            case PAUSE_MENU_CHOICE_EXIT_LEVEL:
                if (g_saveData->episodeIndex == 0) {
                    show = 0;
                } else if (g_saveData->episodeIndex == 5 || g_saveData->levelIndex == 1 ||
                           (g_saveData->levelIndex == 0 && (g_currentEpisode->levels[1].flags & LEVEL_FLAG_VISITED) == 0)) {
                    choice = PAUSE_MENU_CHOICE_EXIT_TO_HIDEOUT;
                }
                break;
            }
            if (show != 0) {
                row->items[row->count++] = choice;
            }
        }
        break;
    case PAUSE_MENU_PAGE_OPTIONS:
        row->count = 0;
        for (u32 i = 0; i < ARRAY_COUNT(g_optionsMenuCandidates) - 1; i++) {
            s32 choice = g_optionsMenuCandidates[i];
            s32 show = 1;
            switch (choice) {
            case PAUSE_MENU_CHOICE_NEW_GAME:
                show = g_elementStack.resumeState == ELEMENT_STACK_TITLE;
                break;
            case PAUSE_MENU_CHOICE_LOAD_GAME:
                break;
            case PAUSE_MENU_CHOICE_SAVE_GAME:
                show = g_elementStack.resumeState != ELEMENT_STACK_TITLE;
                break;
            }
            if (show != 0) {
                row->items[row->count++] = choice;
            }
        }
        break;
    // The language page: one choice per language on offer (PAL's choices after US's), then "Back".
    case PAL_PAUSE_MENU_PAGE_LANGUAGE:
        row->count = 0;
        for (s32 i = 0; i < D_eu_002636EC; i++) {
            row->items[row->count++] = D_eu_002636D8[i] + PAUSE_MENU_CHOICE_COUNT;
        }
        row->items[row->count++] = PAUSE_MENU_CHOICE_BACK;
        break;
    }
    // The row first highlighted: the first free slot for a new game, the slot in use for save and
    // load, "No" on the yes/no questions, the current language on the language page.
    self->cursor = 0;
    switch (page) {
    case PAUSE_MENU_PAGE_NEW_GAME:
        for (self->cursor = 0; self->cursor < (s32)ARRAY_COUNT(g_memoryCard.slots) && ((CardSlot*)g_memoryCard.slots)[self->cursor].totalTime != 0.0f;
             self->cursor++) {
        }
        break;
    case PAUSE_MENU_PAGE_SAVE_GAME:
    case PAUSE_MENU_PAGE_LOAD_GAME:
        if (g_memoryCard.saveSlot != 0) {
            self->cursor = (CardSlot*)g_memoryCard.saveSlot - g_memoryCard.slots;
        }
        break;
    case PAUSE_MENU_PAGE_CONFIRM_QUIT:
    case PAUSE_MENU_PAGE_CARD_UNFORMATTED:
    case PAUSE_MENU_PAGE_NO_SAVE_FILE:
    case PAUSE_MENU_PAGE_CONFIRM_OVERWRITE:
    case PAUSE_MENU_PAGE_CONFIRM_ERASE:
        self->cursor = PAUSE_MENU_CHOICE_NO;
        break;
    case PAL_PAUSE_MENU_PAGE_LANGUAGE:
        self->cursor = D_eu_00263710;
        break;
    }
    // Size the box: the title wrapped into the element's lines over the item rows, as wide as the
    // widest label or the row of labels with their gaps.
    f32 width = 0.0f;
    f32 itemsWidth = 0.0f;
    f32 height = 0.0f;
    PalTextReader reader;
    if (row->title != -1) {
        PushFontScale(self->font, row->titleScale, row->titleScale);
        InitTextReaderFromTextTable(&reader, row->title, self->font, 0);
        BreakTextIntoLines(&reader, 500.0f, &self->lines);
        PopFontScale(self->font);
        height = self->lines.height;
        width = self->lines.width >? width;
    }
    PushFontScale(self->font, row->itemScale, row->itemScale);
    if (row->vertical != 0) {
        height += (f32)self->font->height * self->font->sy * (f32)row->count;
    } else {
        height += (f32)self->font->height * self->font->sy;
    }
    for (s32 i = 0; i < row->count && row->items[i] != -1; i++) {
        MenuChoiceTexts* texts = &D_eu_0026B308[row->items[i]];
        f32 labelWidth = 0.0f;
        if (texts->count != 0) {
            for (s32 j = 0; j < texts->count; j++) {
                InitTextReaderFromTextTable(&reader, texts->textIds[j], self->font, 0);
                labelWidth = SumTextWidth(&reader) >? labelWidth;
            }
        } else {
            InitWideTextReader(&reader, GetMenuChoiceLabel(page, row->items[i]), self->font, 0);
            labelWidth = SumTextWidth(&reader);
        }
        if (row->vertical != 0) {
            itemsWidth = itemsWidth >? labelWidth;
        } else {
            if (i != 0) {
                itemsWidth += (f32)self->font->advance * self->font->sx * 2.0f;
            }
            itemsWidth += labelWidth;
        }
    }
    PopFontScale(self->font);
    width = itemsWidth >? width;
    SetScreenElementSize(self, width + 10.0f, height);
}
