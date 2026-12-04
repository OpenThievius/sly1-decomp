// SPDX-License-Identifier: CC0-1.0
// BYTES 265/300 (88.3%), checked 2026-11-01
// NEAR (only in PAL): python3 tools/check.py nonmatching/eu/DrawScreenElementText.cpp DrawScreenElementText --unit src/main/object_pool.cpp
// Still differs: Rect record from owner fields, virtual call, font scale, buffer builders; matches except self/record-pointer s1/s2 swap (retail self in s2) and load order of f544/f548 vs lui.
// Builds a rect record from the owner's fields, lets the +0x520 object fill it through a virtual call, scales the font and draws via the buffer builders.
struct Actor_eu_001AB558 { u8 pad0[4]; Font* p4; u16 f08; u8 pad1[0x518 - 0xA]; s32 f518; f32 f51C; void* f520; u8 pad2[8]; f32 f52C; f32 f530; u8 pad3[0x10]; f32 f544; f32 f548; };

void SetTextLayoutVerticalPlacement(void* out, s32 v);
void InitWideTextReader(void* buf, void* name, void* p, s32 zero);
void DrawWrappedAlignedText(void* buf, void* out, s32 zero, void* d);
extern u8 D_eu_00263590[];
struct Local_eu_001AB558 { f32 x; f32 y; u8 pad0[0x18]; s32 tag; u8 pad1[0xC]; };

void DrawScreenElementText(Actor_eu_001AB558* self)
{
    Local_eu_001AB558 L;
    u8 buf[0xC0];
    if (self->f08 != 0) {
        u8* rt = (u8*)self + 0x408;
        f32 f544 = self->f544;
        f32 f548 = self->f548;
        s32 s0v = self->f518;
        ((TextBoxLayout*)&L)->Pos(self->f52C, self->f530);
        ((TextBoxLayout*)&L)->Size(f544, f548);
        L.tag = s0v;
        ((TextBoxLayout*)&L)->Color(&L.tag);
        ((TextBoxLayout*)&L)->SetHorizontalAlign((s32)rt);
        ((TextBoxLayout*)&L)->SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(&L, 0);
        void* obj = self->f520;
        if (obj != 0) {
            Font* sub = *(Font**)obj;
            if (sub != 0) {
                const FontVt* d = sub->vt;
                d->drawBox((Font*)((u8*)sub + d->adj9), obj, &L, D_eu_00263590);
            }
        }
        f32 v = self->f51C;
        PushFontScale(self->p4, v, v);
        InitWideTextReader(buf, (u8*)self + 8, self->p4, 0);
        DrawWrappedAlignedText(buf, &L, 0, D_eu_00263590);
        PopFontScale(self->p4);
    }
}
