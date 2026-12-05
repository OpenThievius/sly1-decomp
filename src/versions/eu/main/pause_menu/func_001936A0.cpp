// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the page and the cursor at 0x570 and 0x574, titles and labels as text ids (rows of
// D_eu_0026B308 by item, MenuChoiceTexts of the file's PAL GetMenuChoiceLabel), a language page (0x21) listing D_eu_002636D8, the cursor of that page
// from D_eu_00263710, no labels written ahead and no sound for page 20, and the title measured
// into the element's line record (0x408).
// A page of the pause menu in PAL (g_pauseMenuPages): US MenuPage with its title a text id.
struct PalMenuPage { s32 title; f32 titleScale; f32 itemScale; s32 vertical; s32 count; s32* items; };
extern s32 D_eu_002636EC;
extern s32 D_eu_002636D8[];
extern s32 D_eu_00263710;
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
    case 0:
        row->count = 0;
        for (u32 i = 0; i < 8; i++) {
            s32 item = g_pauseMenuCandidates[i];
            s32 show = 1;
            switch (item) {
            case 4:
                if (g_currentWarpPage == 0) {
                    show = 0;
                }
                break;
            case 5:
                show = 1;
                break;
            case 18: {
                s32 key = (g_saveData->episodeIndex << 8) | g_saveData->levelIndex;
                if (key != 0x204 && key != 0x407) {
                    show = 0;
                    break;
                }
                show = 0;
                StateWalker* walker = FindRaceStateWalker();
                if (walker != 0) {
                    s32 code;
                    GetStateWalkerCurrentKey(walker, &code);
                    if (code < 0x431) {
                        show = code >= 0x42F;
                    }
                }
                break;
            }
            case 19:
                show = g_timerCaptionState == SPRINT_CAPTION_STATE_RUNNING;
                break;
            case 20: {
                s32 key = (g_saveData->episodeIndex << 8) | g_saveData->levelIndex;
                show = 0;
                if (key == 0x304 || key == 0x307 || key == 0x502) {
                    show = 1;
                }
                break;
            }
            case 21:
                if (g_saveData->episodeIndex == 0) {
                    show = 0;
                } else if (g_saveData->episodeIndex == 5 || g_saveData->levelIndex == 1 ||
                           (g_saveData->levelIndex == 0 && (g_currentEpisode->levels[1].flags & LEVEL_FLAG_VISITED) == 0)) {
                    item = 0x16;
                }
                break;
            }
            if (show != 0) {
                row->items[row->count++] = item;
            }
        }
        break;
    case 0x17:
        row->count = 0;
        for (u32 i = 0; i < 9; i++) {
            s32 item = g_optionsMenuCandidates[i];
            s32 show = 1;
            switch (item) {
            case 6:
                show = g_elementStack.resumeState == 1;
                break;
            case 7:
                break;
            case 8:
                show = g_elementStack.resumeState != 1;
                break;
            }
            if (show != 0) {
                row->items[row->count++] = item;
            }
        }
        break;
    // The language page: one choice per language on offer, then "Back".
    case 0x21:
        row->count = 0;
        for (s32 i = 0; i < D_eu_002636EC; i++) {
            row->items[row->count++] = D_eu_002636D8[i] + 0x1B;
        }
        row->items[row->count++] = 0x11;
        break;
    }
    // The row first highlighted: the first free slot for a new game, the slot in use for save and
    // load, "No" on the yes/no questions, the current language on the language page.
    self->cursor = 0;
    switch (page) {
    case 16:
        for (self->cursor = 0; self->cursor < 3 && ((CardSlot*)g_memoryCard.slots)[self->cursor].totalTime != 0.0f;
             self->cursor++) {
        }
        break;
    case 11:
    case 17:
        if (g_memoryCard.saveSlot != 0) {
            self->cursor = (CardSlot*)g_memoryCard.saveSlot - g_memoryCard.slots;
        }
        break;
    case 2:
    case 4:
    case 7:
    case 14:
    case 18:
        self->cursor = 1;
        break;
    case 0x21:
        self->cursor = D_eu_00263710;
        break;
    }
    // Size the box: the title wrapped into the element's lines over the item rows, as wide as the
    // widest label or the row of labels with their gaps.
    f32 width = 0.0f;
    f32 items = width;
    f32 height = width;
    PalTextReader tr;
    if (row->title != -1) {
        PushFontScale(self->font, row->titleScale, row->titleScale);
        InitTextReaderFromTextTable(&tr, row->title, self->font, 0);
        BreakTextIntoLines(&tr, 500.0f, &self->lines);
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
        MenuChoiceTexts* r = &D_eu_0026B308[row->items[i]];
        f32 w = 0.0f;
        if (r->count != 0) {
            for (s32 j = 0; j < r->count; j++) {
                InitTextReaderFromTextTable(&tr, r->textIds[j], self->font, 0);
                w = SumTextWidth(&tr) >? w;
            }
        } else {
            InitWideTextReader(&tr, GetMenuChoiceLabel(page, row->items[i]), self->font, 0);
            w = SumTextWidth(&tr);
        }
        if (row->vertical != 0) {
            items = items >? w;
        } else {
            if (i != 0) {
                items += (f32)self->font->advance * self->font->sx * 2.0f;
            }
            items += w;
        }
    }
    PopFontScale(self->font);
    width = items >? width;
    SetScreenElementSize(self, width + 10.0f, height);
}
