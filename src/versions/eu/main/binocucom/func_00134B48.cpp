// SPDX-License-Identifier: CC0-1.0
#include "object_finder.h"
#include "pal_screen_element.h"
// PAL's own definition: a label's name is read into a text reader (0xC0 bytes, func_eu_0015DCB8)
// and laid out into the Binocucom screen's line record at 0x408 (func_eu_0015E4A8), whose height (0x410)
// places and sizes the label; the layout carries that record in its word at 0x14 and has a fourth
// word to clear (func_eu_001374E0); the reader is drawn (func_eu_0015E7E0), and the screen is PAL's
// 512 lines high. The frame shows the order of the body's locals: the layout at 0xB0, the style at
// 0xD0 and the reader at 0xF0, though the style is filled after the reader is read, so the three
// are declared together and the style assigned where US constructs it. The colour's quadword sits
// in the slot the first loop's temporaries freed (0xA0) and its address is formed at the call:
// its word is written through Words() as it is passed, where US's form hoists the address.
void InitWideTextReader(PalTextReader* out, u8* text, Font* font, s32 zero);
void BreakTextIntoLines(PalTextReader* reader, PalTextLines* lines, f32 w);
void DrawWrappedAlignedText(PalTextReader* reader, TextBoxLayout* layout, s32 zero, PacketWriter* gs);
void SetTextLayoutVerticalPlacement(TextBoxLayout* layout, s32 value);

struct MarkerLabelLayout {
    static s32* Words(Quad4& q)
    {
        return q.w;
    }

    static void Reset(TextBoxLayout* l)
    {
        Quad4 col;
        l->Pos(0.0f, 0.0f);
        l->Size(640.0f, 468.610168f);
        Words(col)[0] = 0xFF808080;
        l->Color(Words(col));
        l->SetHorizontalAlign(0);
        l->SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(l, 0);
    }
};

void DrawBinocucomPointLabels(PalBinocucomScreen* self, PacketWriter* gs)
{
    TextPointObject* objs[32];
    Vec4 pos;
    Vec4 screen;
    s32 i;
    s32 shown = 0;
    TextPointObject* nearest = 0;
    // The text points within 4000 and in view, farthest first; the one nearest the screen's focus
    // point is the main one.
    s32 count = GatherObjectsById(g_currentWorld, 5, 0x82, 0, 0x20, objs);
    SortElements(objs, count, 4, (s32 (*)(const void*, const void*))CompareObjectsFarthestFirst);
    f32 best = 3.4028235e+38f;
    for (i = 0; i < count; i++) {
        TextPointObject* point = objs[i];
        ConvertPositionToWorld(point, &pos);
        Camera* cam = g_camera;
        Vu0::Vec d = Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(cam->position));
        if (4000.0f < Vu0::ToFloat(Vu0::Length(d))) {
            continue;
        }
        u128 ones = Vu0::Ones();
        Vu0::Vec r = Vu0::Vec::Scalar(0.0f);
        if ((Vu0::PlaneSigns(Vu0::Vec::Of(cam->planes[0]).q, Vu0::Vec::Of(cam->planes[1]).q, Vu0::Vec::Of(cam->planes[2]).q, d.q, ones, r.q) ^ 0xF0) != 0) {
            ResetTextPointToHalf(point);
        } else {
            objs[shown++] = point;
            ProjectPointToCamera(g_camera, &pos, (f32*)&screen);
            Vu0::Vec e = Vu0::Sub(Vu0::Vec::Of(screen), Vu0::Vec::Of(g_pointLabelFocusPoint));
            f32 c = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(e, e)));
            if (c < best) {
                nearest = point;
                best = c;
            }
        }
    }
    // Each label: its text with spaces for underscores, faded and shrunk away from the screen's
    // centre (the others more), framed, with a pointer line down to the point.
    for (i = 0; i < shown; i++) {
        TextPointObject* point = objs[i];
        ConvertPositionToWorld(point, &pos);
        PalTextBoxLayout layout;
        FrameStyle style;
        PalTextReader reader;
        const f32* k = g_pointLabelAlphaParabola;
        const ValueRange* lim = &g_unitRange;
        ProjectPointToCamera(g_camera, &pos, (f32*)&screen);
        Vu0::Vec e = Vu0::Vec::Of(screen);
        f32 len = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(e.q, e.q)));
        f32 scale = k[0] + len * (k[1] + len * k[2]);
        f32 alpha = lim->Limit(scale);
        if (point != nearest) {
            alpha *= g_pointLabelOtherAlpha;
        }
        point->labelAlpha = ApproachValueWithRamp(point->labelAlpha, alpha, g_gameClock.step, (RampProfile*)g_pointLabelAlphaRamp, 0);
        point->labelScale = ApproachValueWithRamp(point->labelScale, point == nearest ? g_pointLabelNearestScale : g_pointLabelOtherScale, g_gameClock.step, (RampProfile*)g_pointLabelScaleRamp, 0);
        PushFontScale(self->font, point->labelScale, point->labelScale);
        MarkerLabelLayout::Reset(&layout);
        InitWideTextReader(&reader, point->text, self->font, 0);
        BreakTextIntoLines(&reader, &self->lines, g_pointLabelWidth * point->labelScale);
        f32 h = self->lines.height;
        f32 x = screen.x * 320.0f + 320.0f + g_pointLabelOffsetX * point->labelScale;
        f32 y = screen.y * -234.305084f + 234.305084f + g_pointLabelOffsetY * point->labelScale - h;
        layout.x = x;
        layout.y = y;
        layout.w = g_pointLabelWidth * point->labelScale;
        layout.h = h;
        layout.horizontalAlign = (s32)&self->lines;  // PAL's line record (text_box_layout.h)
        style = g_binocucomPointLabelStyle;
        Font* font = GetFontById(2);
        style.font = font;
        ((u8*)&style.color)[3] = (s32)(alpha * (f32)((u8*)&style.color)[3]);
        style.paddingX *= point->labelScale;
        style.paddingY *= point->labelScale;
        StyleDrawer::Draw(&style, &layout, gs);
        ((u8*)&layout.color)[3] = (s32)(alpha * (f32)((u8*)&layout.color)[3]);
        DrawWrappedAlignedText(&reader, &layout, 0, gs);
        BeginGifTag(gs, 0xC1, 3, 0x441);
        AddGifRgbaEntry(gs, self->frame->color);
        AddGifXyzfEntry(gs, PalScreenToGs::X(x + g_pointLabelLeaderOffsetX * point->labelScale), PalScreenToGs::Y(y + self->lines.height + g_pointLabelLeaderOffsetY * point->labelScale), 0, 0);
        y = screen.y * -234.305084f + 234.305084f;
        x = screen.x * 320.0f + 320.0f;
        AddGifXyzfEntry(gs, PalScreenToGs::X(x), PalScreenToGs::Y(y), 0, 0);
        PopFontScale(self->font);
    }
}
