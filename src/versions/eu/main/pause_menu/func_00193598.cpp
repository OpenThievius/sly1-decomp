// SPDX-License-Identifier: CC0-1.0
// PAL: the text lookup grew a switch: each row of g_choiceTextIds holds a mode and two text ids, and mode 2 picks one by the index (a flag, a pad state bit) before the id is turned into text.
// A menu choice's label in PAL (g_choiceTextIds, by choice): how many text ids it has and the ids.
// 0 ids: a save slot's summary, built here; 1: that text; 2: one of the two, by a setting.
struct MenuChoiceTexts {
    s32 count;
    s32 textIds[2];
};
extern MenuChoiceTexts g_choiceTextIds[];
extern u16 g_wideSaveSlotLabels[][0x100];   // a 16-bit summary per save slot
void FormatGameSummary(GameProgress* self, u16* dst);
const char* GetTextTableEntry(s32 i);
#define PAL_TEXT_NEW_GAME_SLOT 0x86   // "New Game"
#define PAL_TEXT_EMPTY_SLOT 0x87      // "Empty"

// The label of a menu choice in PAL: its text id, or one of two by the setting it shows, from
// the language's text table; a save slot's choice gets its summary (or "New Game"/"Empty").
void* GetMenuChoiceLabel(s32 page, s32 choice)
{
    s32 textId = -1;
    MenuChoiceTexts* texts;
    void* label = 0;
    texts = &g_choiceTextIds[choice];

    switch (texts->count) {
    case 1:
        textId = texts->textIds[0];
        break;
    case 2:
        switch (choice) {
        case PAUSE_MENU_CHOICE_QUIT:
            textId = g_showSaveAndQuit != 0 ? texts->textIds[1] : texts->textIds[0];
            break;
        case PAUSE_MENU_CHOICE_VIBRATION:
            textId = texts->textIds[IsPadPatternEnabled(g_saveData) == 0];
            break;
        case PAUSE_MENU_CHOICE_MUSIC:
            textId = texts->textIds[(g_saveData->optionBits & GAME_OPTION_MUSIC_OFF) != 0];
            break;
        case PAUSE_MENU_CHOICE_SPEAKERS:
            textId = texts->textIds[(g_saveData->optionBits & GAME_OPTION_SPEAKERS_MONO) != 0];
            break;
        case PAUSE_MENU_CHOICE_LOOK_CONTROL:
            textId = texts->textIds[(g_saveData->optionBits & GAME_OPTION_INVERT_LOOK) != 0];
            break;
        case PAUSE_MENU_CHOICE_TURRET_CONTROL:
            textId = texts->textIds[(g_saveData->optionBits & GAME_OPTION_INVERT_TURRET) != 0];
            break;
        case PAUSE_MENU_CHOICE_JET_PACK_CONTROL:
            textId = texts->textIds[(g_saveData->optionBits & GAME_OPTION_INVERT_JET_PACK) != 0];
            break;
        }
        break;
    // A save slot: its summary when used; when free "New Game" on the new and load pages
    // (PAL text ids PAL_TEXT_NEW_GAME_SLOT, PAL_TEXT_EMPTY_SLOT), "Empty" elsewhere.
    case 0: {
        s32 slotIndex = choice - PAUSE_MENU_CHOICE_SAVE_SLOT_0;
        CardSlot* slot = &g_memoryCard.slots[slotIndex];
        if (slot->totalTime != 0.0f) {
            label = g_wideSaveSlotLabels[slotIndex];
            FormatGameSummary(&slot->data, (u16*)label);
        } else {
            textId = PAL_TEXT_EMPTY_SLOT;
            if (page <= PAUSE_MENU_PAGE_LOAD_GAME) {
                if (page >= PAUSE_MENU_PAGE_NEW_GAME) {
                    textId = PAL_TEXT_NEW_GAME_SLOT;
                }
            }
        }
        break;
    }
    }
    if (textId != -1) {
        label = (void*)GetTextTableEntry(textId);
    }
    return label;
}
