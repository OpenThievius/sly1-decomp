// SPDX-License-Identifier: CC0-1.0
// PAL: the text lookup grew a switch: each row of D_eu_0026B308 holds a mode and two text ids, and mode 2 picks one by the index (a flag, a pad state bit) before the id is turned into text.
// A menu choice's label in PAL (D_eu_0026B308, by choice): how many text ids it has and the ids.
// 0 ids: a save slot's summary, built here; 1: that text; 2: one of the two, by a setting.
struct MenuChoiceTexts {
    s32 count;
    s32 textIds[2];
};
extern MenuChoiceTexts D_eu_0026B308[];
extern s32 D_eu_0026ABE4;
extern CardSlot D_eu_00265CD0[];     // the card's slots from the tenth, the save slots' choices 10 to 12
extern u16 D_eu_0026B530[][0x100];   // a 16-bit summary per save slot
void FormatGameSummary(GameProgress* self, u16* dst);
const char* GetTextTableEntry(s32 i);

// The label of a menu choice in PAL: its text id, or one of two by the setting it shows, from
// the language's text table; a save slot's choice gets its summary (or "New Game"/"Empty").
void* GetMenuChoiceLabel(s32 x, s32 index)
{
    s32 id = -1;
    MenuChoiceTexts* row;
    void* out = 0;
    row = &D_eu_0026B308[index];

    switch (row->count) {
    case 1:
        id = row->textIds[0];
        break;
    case 2:
        switch (index) {
        case 9:
            id = D_eu_0026ABE4 != 0 ? row->textIds[1] : row->textIds[0];
            break;
        case 13:
            id = row->textIds[IsPadPatternEnabled(g_saveData) == 0];
            break;
        case 15:
            id = row->textIds[(g_saveData->optionBits & 0x80) != 0];
            break;
        case 16:
            id = row->textIds[(g_saveData->optionBits & 0x40) != 0];
            break;
        case 24:
            id = row->textIds[(g_saveData->optionBits & 0x200) != 0];
            break;
        case 25:
            id = row->textIds[(g_saveData->optionBits & 0x400) != 0];
            break;
        case 26:
            id = row->textIds[(g_saveData->optionBits & 0x800) != 0];
            break;
        }
        break;
    // A save slot: its summary when used; when free "New Game" on the new and load pages
    // (0x10, 0x11), "Empty" elsewhere.
    case 0: {
        s32 n = index - 10;
        CardSlot* slot = &D_eu_00265CD0[n];
        if (slot->totalTime != 0.0f) {
            out = D_eu_0026B530[n];
            FormatGameSummary(&slot->data, (u16*)out);
        } else {
            id = 0x87;
            if (x < 0x12) {
                if (x >= 0x10) {
                    id = 0x86;
                }
            }
        }
        break;
    }
    }
    if (id != -1) {
        out = (void*)GetTextTableEntry(id);
    }
    return out;
}
