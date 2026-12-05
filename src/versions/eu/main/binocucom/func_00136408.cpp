// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: 16-bit text (func_eu_001E3018/001E3050), the line record at 0x408, state and textSince at
// 0x570/0x578, line breaks laid out by func_eu_0015E4A8, no line-start scan.
s32 GetWideStringLength(const char* s);
s32 CopyWideString(void* dst, const char* src);
void* InitWideTextReader(void* buf, void* name, Font* v, s32 zero);  // returns buf
void BreakTextIntoLines(void* buf, void* list, f32 lim);

void SetBinocucomText(PalBinocucomScreen* self, const char* text)
{
    PalTextReader reader;
    f32 scale;
    f32 width;

    if (text != 0 && GetWideStringLength(text) != 0) {
        CopyWideString(self->text, text);
        // Wrap it at the size it is drawn at, into the line record.
        scale = 1.0f;
        if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) scale = TEXT_SCALE_CUTSCENE;
        PushFontScale(self->font, scale, scale);
        InitWideTextReader(&reader, self->text, self->font, 0);
        width = TEXT_WIDTH;
        if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) width = TEXT_WIDTH_CUTSCENE;
        BreakTextIntoLines(&reader, &self->lines, width);
        PopFontScale(self->font);
    } else {
        self->text[0] = 0;
    }
    self->textSince = g_gameClock.time;
}
