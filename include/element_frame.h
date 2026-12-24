// SPDX-License-Identifier: CC0-1.0
// The frame drawn behind a screen element (ScreenElement::frame): giving the element its style, and drawing the
// frame as faint as the element is.
#ifndef ELEMENT_FRAME_H
#define ELEMENT_FRAME_H

#include "common.h"
#include "frame_style_box.h"
#include "gs_color.h"
#include "layout_builder.h"
#include "screen_element.h"
#include "functions/font.h"
#include "functions/render_frame.h"

// Gives an element a frame style, and the style its font (SCREEN_ELEMENT_FRAME_FONT). The caller first tests for the font.
static inline void SetElementFrame(ScreenElement* self, FrameStyle* style)
{
    self->frame = style;
    self->frame->font = GetFontById(SCREEN_ELEMENT_FRAME_FONT);
}

// Sets a layout up for an element's text, which begins at the layout's top.
static inline void SetElementLayout(ScreenElement* self, LayoutBuilder* layout, f32 x, f32 y, f32 w, f32 h,
                                    s32 colorWord, s32 horizontal = TEXT_ALIGN_START)
{
#ifdef VERSION_EU
    layout->Set(x, y, w, h, colorWord, &self->lines, horizontal, TEXT_ALIGN_START);
#else
    layout->Set(x, y, w, h, colorWord, horizontal, TEXT_ALIGN_START);
#endif
}

// Draws an element's frame, if it has one, around a layout and faded by the element's blend. The style is shared:
// its color is put back.
static inline void DrawFadedElementFrame(ScreenElement* self, TextBoxLayout* layout)
{
    if (self->frame) {
        Rgba color = self->frame->color;
        FadeColorAlpha(&self->frame->color, self->blend);
        DrawFrameStyleBox(self->frame, layout, &g_gsPacketWriter);
        self->frame->color = color;
    }
}

#endif
