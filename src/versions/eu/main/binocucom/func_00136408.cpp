// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: 16-bit text (func_eu_001E3018/001E3050), the line record at 0x408, state and textSince at
// 0x570/0x578, line breaks laid out by func_eu_0015E4A8, no line-start scan.
s32 GetWideStringLength(const char* s);
s32 CopyWideString(void* dst, const char* src);
void* InitWideTextReader(void* buf, void* name, Font* v, s32 zero);  // returns buf
void BreakTextIntoLines(void* buf, void* list, f32 lim);

void SetBinocucomText(PalBinocucomScreen* self, const char* name)
{
    PalTextReader buf;
    s32 wide;
    s32 r;
    f32 scale;
    f32 lim;
    GameClock* tab;

    if (name == 0) goto fail;
    if ((r = GetWideStringLength(name)) == 0) goto fail;
    CopyWideString(self->text, name);
    wide = 4;
    scale = 1.0f;
    if (self->state == wide) scale = 0.8f;
    PushFontScale(self->font, scale, scale);
    InitWideTextReader(&buf, self->text, self->font, 0);
    lim = 280.0f;
    if (self->state == wide) lim = 380.0f;
    BreakTextIntoLines(&buf, &self->lines, lim);
    PopFontScale(self->font);
    goto tail;
fail:
    self->text[0] = 0;
tail:
    tab = &g_gameClock;
    self->textSince = tab->time;
}
