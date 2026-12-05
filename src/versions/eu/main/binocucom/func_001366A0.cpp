// SPDX-License-Identifier: CC0-1.0
// PAL's own definition: the Binocucom screen's fields sit later (state 0x570, frame 0x520, colour 0x580, glyph
// 0x584, bands 0x5A4); its text is 16-bit (a reader of 0xC0 bytes, func_eu_0015DCB8, and PAL's copy
// and append, func_eu_001E3050, func_eu_001E3178); the line breaks are a record of their own (0x408,
// laid out by func_eu_0015E4A8 in SetBinocucomText), copied whole and cut at the line being typed
// when the text is taller than the Binocucom screen (0x548); the layout has a fourth word (func_eu_001374E0),
// the text's layout takes the copied record in its first word, and the screen is PAL's 512 lines
// high.
//
// The record is copied first and its address taken after, before the cut: retail sets the pointer
// from the block move's own destination register (`addiu a2,sp,0x520 ... move s5,a2`), the copy
// PRE makes of a frame address computed again after the move. That needs the first CSE to see the
// pointer's set and the walk in different paths, or it folds the walk's base into the frame
// (`addiu a0,sp,0x538`) and nothing is left for PRE. Retail's code holds no label there; the
// compiled-out assertion before the walk ends the path with its loop notes (docs/toolchain/gcse.md,
// "A frame address computed after a block move").
#include "debug_assert.h"
#include "pal_screen_element.h"

void DrawBinocucomReticle(PalBinocucomScreen* self, PacketWriter* gs);
void DrawBinocucomCompass(PalBinocucomScreen* self, PacketWriter* gs);
void DrawBinocucomZoomGaugeAndLabels(PalBinocucomScreen* self, PacketWriter* gs);
void DrawBinocucomRim(PalBinocucomScreen* self, PacketWriter* gs);
void DrawBinocucomRewardOverlays(PalBinocucomScreen* self, PacketWriter* gs);
void* InitWideTextReader(void* buf, void* name, Font* v, s32 zero);  // returns buf
s32 CopyWideString(void* dst, const char* src);
void SeekTextReader(TextReader* self, s32 n);
s32 GetTextReaderLength(void* reader);
void AppendStringToWide(u16* dst, const u8* src);
void DrawWrappedAlignedText(void* reader, TextBoxLayout* layout, TextBoxLayout* frame, PacketWriter* gs);
void DrawFontString(Font *self, const char *str, TextBoxLayout *par, Vec4U *clip, PacketWriter *s);
void SetTextLayoutVerticalPlacement(TextBoxLayout* layout, s32 value);

struct PalPlacedLayout {
    static s32* Words(Quad4& q)
    {
        return q.w;
    }

    static TextBoxLayout* Set(TextBoxLayout* l, f32 x, f32 y, f32 w, f32 h, s32 color, s32 first)
    {
        Quad4 col;
        l->Pos(x, y);
        l->Size(w, h);
        col.w[0] = color;
        l->Color(Words(col));
        l->SetHorizontalAlign(first);
        l->SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(l, 0);
        return l;
    }
};

void DrawBinocucomScreen(PalBinocucomScreen* self)
{
    if (AreMenusClosed() == 0) {
        return;
    }
    // The view: everything in states 1 and 2, the reticle alone in state 5.
    switch (self->state) {
    case BINOCUCOM_STATE_LOOK:
    case BINOCUCOM_STATE_CONVERSATION:
        DrawBinocucomReticle(self, &g_gsPacketWriter);
        AddDmaRefTag(&g_gsPacketWriter, self->lensMaskQwc, self->lensMaskPacket);
        DrawBinocucomCompass(self, &g_gsPacketWriter);
        DrawBinocucomZoomGaugeAndLabels(self, &g_gsPacketWriter);
        DrawBinocucomRim(self, &g_gsPacketWriter);
        DrawBinocucomRewardOverlays(self, &g_gsPacketWriter);
        break;
    case BINOCUCOM_STATE_CUTSCENE_CAPTION:
        break;
    case BINOCUCOM_STATE_TURRET_SIGHT:
        DrawBinocucomReticle(self, &g_gsPacketWriter);
        break;
    }
    // The text box: three lines 280 wide, two lines 380 wide in state 4, and faded out while the
    // arc elements blend in.
    f32 scale = 1.0f;
    if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        scale = 0.8f;
    }
    if (self->state == BINOCUCOM_STATE_FRAMED_CAPTION && self->text[0] == 0) {
        return;
    }
    PushFontScale(self->font, scale, scale);
    Rgba4 color = *(Rgba4*)&self->textColor;
    Rgba4 frameColor;
    if (self->frame != 0) {
        frameColor = *(Rgba4*)&self->frame->color;
    } else {
        *(u32*)&frameColor = 0;
    }
    f32 offY = 0.0f;
    f32 offX = offY;
    f32 line = (f32)self->font->height * self->font->sy;
    f32 width = 280.0f;
    f32 height = line * 3.0f;
    switch (self->state) {
    case BINOCUCOM_STATE_FRAMED_CAPTION:
        offY = -8.0f;
        break;
    case BINOCUCOM_STATE_CUTSCENE_CAPTION:
        height = line + line;
        width = 380.0f;
        offX = -50.0f;
        offY = 54.0f;
        break;
    }
    s32 grey = 0xFF808080;
    PalTextBoxLayout box;
    PalPlacedLayout::Set(&box, offX + 180.0f, offY + 362.610168f, width, height, grey, 0);
    f32 fade = 1.0f;
    if (((PalHeldItemSparkle*)&g_leftArcElement)->target != 0) {
        fade = ((PalHeldItemSparkle*)&g_leftArcElement)->blend <? fade;
    }
    if (((PalHeldItemSparkle*)&g_rightArcElement)->target != 0) {
        fade = ((PalHeldItemSparkle*)&g_rightArcElement)->blend <? fade;
    }
    if (fade < 1.0f) {
        u8 a = ByteLerp::Of(0, color.a, fade);
        Rgba4 t = color;
        t.a = a;
        color = t;
        a = ByteLerp::Of(0, frameColor.a, fade);
        Rgba4 u = frameColor;
        u.a = a;
        frameColor = u;
    }
    // State 3 frames the box.
    if (self->state == BINOCUCOM_STATE_FRAMED_CAPTION && self->frame != 0) {
        FrameStyle* style = self->frame;
        Rgba4 saved = *(Rgba4*)&style->color;
        *(Rgba4*)&style->color = frameColor;
        StyleDrawer::Draw(self->frame, &box, &g_gsPacketWriter);
        *(Rgba4*)&self->frame->color = saved;
    }
    // The text typed so far, scrolling up a line as each new line is typed, with a cursor at its
    // end (blinking once all is typed).
    if (self->text[0] != 0) {
        PalTextReader all;
        InitWideTextReader(&all, self->text, self->font, 0);
        s32 total = CountTextChars(&all);
        s32 shown = (s32)((g_gameClock.time - self->textSince) * self->charsPerSecond);
        u16 text[0x200];
        PalTextLines lines = self->lines;
        if (!(shown < total)) {
            shown = total;
        }
        f32 scroll = 0.0f;
        CopyWideString(text, (const char*)self->text);
        PalTextReader typed;
        InitWideTextReader(&typed, text, self->font, 0);
        SeekTextReader((TextReader*)&typed, shown);
        if (height < self->h) {
            s32 at = GetTextReaderLength(&typed);
            PalTextLines* p = &lines;
            // The walk reads at most the record's 32 lines. Retail's code keeps the compiled-out
            // macro's loop notes (docs/toolchain/gcse.md, "A frame address computed after a block move").
            ASSERT(p->count <= 32);
            s32 i = 1;
            for (s32* start = &p->lines[1].start; i < lines.count; i++, start += 2) {
                if (at < *start) {
                    lines.count = i;
                    lines.height = (f32)i * ((f32)self->font->height * self->font->sy);
                    break;
                }
            }
            s32 row = lines.count;
            if (row > 0 && row < self->lines.count) {
                f32 start = (f32)self->lines.lines[row - 1].start / self->charsPerSecond;
                f32 end = (f32)self->lines.lines[row].start / self->charsPerSecond;
                scroll = ((g_gameClock.time - self->textSince) - start) / (end - start);
            }
        }
        s32 cursor;
        if (shown < total) {
            cursor = 1;
        } else {
            cursor = (s32)(g_gameClock.time * 4.0f) & 1;
        }
        if (cursor != 0) {
            AppendStringToWide(text, (const u8*)"&.~ffffff|");
        }
        f32 y = ((f32)lines.count + scroll) * ((f32)self->font->height * self->font->sy);
        PalTextBoxLayout layout;
        f32 noScroll = 0.0f;
        PalPlacedLayout::Set(&layout, offX + 180.0f, (offY + 362.610168f) - (noScroll >? (y - height)),
                                   width, y, *(s32*)&color, (s32)&lines);
        DrawWrappedAlignedText(&typed, &layout, &box, &g_gsPacketWriter);
    }
    PopFontScale(self->font);
    // The button glyph, pulsing in size.
    if (self->buttonGlyph != 0) {
        char glyph[2] = { self->buttonGlyph, 0 };
        f32 s = Cosine(WrapAngle(g_gameTime * 10.0f)) * 0.5f + 0.5f;
        f32 size = (1.0f - s) * 0.3f + s * 0.4f;
        Font* font = GetFontById(1);
        f32 x;
        f32 y;
        if (self->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
            x = 532.0f;
            y = 448.610168f;
        } else {
            x = offX + 482.0f;
            y = offY + 448.610168f;
        }
        PushFontScale(font, size, size);
        s32 glyphColor = 0xFF808080;
        PalTextBoxLayout at;
        PalTextBoxLayout* l = (PalTextBoxLayout*)PalPlacedLayout::Set(&at, x, y, 0.0f, 0.0f, glyphColor, 0);
        l->verticalAlign = TEXT_ALIGN_CENTER;
        l->palVerticalAlign = TEXT_ALIGN_CENTER;
        DrawFontString(font, glyph, (TextBoxLayout*)l, 0, &g_gsPacketWriter);
        PopFontScale(font);
    }
}
