// SPDX-License-Identifier: CC0-1.0
#include "math_constants.h"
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
        l->Size(SCREEN_WIDTH, PAL_SCREEN_HEIGHT);
        Words(col)[0] = 0xFF808080;
        l->Color(Words(col));
        l->SetHorizontalAlign(0);
        l->SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(l, 0);
    }
};

void DrawBinocucomPointLabels(PalBinocucomScreen* self, PacketWriter* gs)
{
    TextPointObject* points[32];
    Vec4 position;
    Vec4 projected;
    s32 i;
    s32 shown = 0;
    TextPointObject* nearest = 0;
    // The text points within 4000 and in view, farthest first; the one nearest the projected's focus
    // projected nearest the focus point the main one.
    s32 count = GatherObjectsById(g_currentWorld, OBJECT_SEARCH_WORLD, 0x82, 0, 0x20, points);
    SortElements(points, count, 4, (s32 (*)(const void*, const void*))CompareObjectsFarthestFirst);
    f32 nearestDistance = F32_MAX;
    for (i = 0; i < count; i++) {
        TextPointObject* point = points[i];
        ConvertPositionToWorld(point, &position);
        Camera* camera = g_camera;
        Vu0::Vec fromCamera = Vu0::Sub(Vu0::Vec::Of(position), Vu0::Vec::Of(camera->position));
        if (4000.0f < Vu0::ToFloat(Vu0::Length(fromCamera))) {
            continue;
        }
        u128 ones = Vu0::Ones();
        Vu0::Vec zero = Vu0::Vec::Scalar(0.0f);
        if ((Vu0::PlaneSigns(Vu0::Vec::Of(camera->planes[0]).q, Vu0::Vec::Of(camera->planes[1]).q, Vu0::Vec::Of(camera->planes[2]).q, fromCamera.q, ones, zero.q) ^ 0xF0) != 0) {
            ResetTextPointToHalf(point);
        } else {
            points[shown++] = point;
            ProjectPointToCamera(g_camera, &position, (f32*)&projected);
            Vu0::Vec fromFocus = Vu0::Sub(Vu0::Vec::Of(projected), Vu0::Vec::Of(g_pointLabelFocusPoint));
            f32 distance = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(fromFocus, fromFocus)));
            if (distance < nearestDistance) {
                nearest = point;
                nearestDistance = distance;
            }
        }
    }
    // Each label: its text with spaces for underscores, faded and shrunk away from the projected's
    // centre (the others more), framed, with a pointer line down to the point.
    for (i = 0; i < shown; i++) {
        TextPointObject* point = points[i];
        ConvertPositionToWorld(point, &position);
        PalTextBoxLayout layout;
        FrameStyle style;
        PalTextReader reader;
        const f32* alphaCurve = g_pointLabelAlphaParabola;
        const ValueRange* unitRange = &g_unitRange;
        ProjectPointToCamera(g_camera, &position, (f32*)&projected);
        Vu0::Vec fromCenter = Vu0::Vec::Of(projected);
        f32 distance = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(fromCenter.q, fromCenter.q)));
        f32 curve = alphaCurve[0] + distance * (alphaCurve[1] + distance * alphaCurve[2]);
        f32 alpha = unitRange->Limit(curve);
        if (point != nearest) {
            alpha *= g_pointLabelOtherAlpha;
        }
        point->labelAlpha = ApproachValueWithRamp(point->labelAlpha, alpha, g_gameClock.step, (RampProfile*)g_pointLabelAlphaRamp, 0);
        point->labelScale = ApproachValueWithRamp(point->labelScale, point == nearest ? g_pointLabelNearestScale : g_pointLabelOtherScale, g_gameClock.step, (RampProfile*)g_pointLabelScaleRamp, 0);
        PushFontScale(self->font, point->labelScale, point->labelScale);
        MarkerLabelLayout::Reset(&layout);
        InitWideTextReader(&reader, point->text, self->font, 0);
        BreakTextIntoLines(&reader, &self->lines, g_pointLabelWidth * point->labelScale);
        f32 height = self->lines.height;
        f32 x = projected.x * SCREEN_CENTER_X + SCREEN_CENTER_X + g_pointLabelOffsetX * point->labelScale;
        f32 y = projected.y * -234.305084f + 234.305084f + g_pointLabelOffsetY * point->labelScale - height;
        layout.x = x;
        layout.y = y;
        layout.w = g_pointLabelWidth * point->labelScale;
        layout.h = height;
        layout.horizontalAlign = (s32)&self->lines;  // PAL's line record (text_box_layout.h)
        style = g_binocucomPointLabelStyle;
        Font* frameFont = GetFontById(2);
        style.font = frameFont;
        ((u8*)&style.color)[3] = (s32)(alpha * (f32)((u8*)&style.color)[3]);
        style.paddingX *= point->labelScale;
        style.paddingY *= point->labelScale;
        StyleDrawer::Draw(&style, &layout, gs);
        ((u8*)&layout.color)[3] = (s32)(alpha * (f32)((u8*)&layout.color)[3]);
        DrawWrappedAlignedText(&reader, &layout, 0, gs);
        BeginGifTag(gs, GS_PRIM_LINE | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS, 3, GIF_REGS3(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
        AddGifRgbaEntry(gs, self->frame->color);
        AddGifXyzfEntry(gs, PalScreenToGs::X(x + g_pointLabelLeaderOffsetX * point->labelScale), PalScreenToGs::Y(y + self->lines.height + g_pointLabelLeaderOffsetY * point->labelScale), 0, 0);
        y = projected.y * -234.305084f + 234.305084f;
        x = projected.x * SCREEN_CENTER_X + SCREEN_CENTER_X;
        AddGifXyzfEntry(gs, PalScreenToGs::X(x), PalScreenToGs::Y(y), 0, 0);
        PopFontScale(self->font);
    }
}
