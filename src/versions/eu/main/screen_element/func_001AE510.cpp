// SPDX-License-Identifier: CC0-1.0
// PAL: sets the label of the two known objects from a text id (0x4C, 0x4B) through the object's own method.

struct Obj_1AE510;
struct Key_eu_1AE510 { s16 id; s16 pad; };
struct Obj_eu_1AE510;
typedef void (*Fn_eu_1AE510)(Obj_eu_1AE510* self, Key_eu_1AE510* key);
struct Obj_eu_1AE510 { Fn_eu_1AE510* vt; void* f4; };

void SetupScreenElementText(Obj_1AE510* self);

void InitLetterGlyphElement(Obj_1AE510* base)
{
    Obj_eu_1AE510* self = (Obj_eu_1AE510*)base;
    Key_eu_1AE510 key;
    SetupScreenElementText(base);
    self->f4 = GetFontById(2);
    if ((u8*)self == (u8*)&g_mzRubyResponseGlyphElement) {
        key.pad = 0;
        key.id = 0x4C;
    } else if ((u8*)self == (u8*)&g_mzRubyCallGlyphElement) {
        key.pad = 0;
        key.id = 0x4B;
    }
    self->vt[8](self, &key);
}
