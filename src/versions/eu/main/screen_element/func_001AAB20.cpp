// SPDX-License-Identifier: CC0-1.0
// PAL: f234 and f238 sit 784 (0x310) bytes further on than in US.
struct PalSizedElement {
    u8 pad[0x234 + 0x310];
    f32 f234;
    f32 f238;
};

void PlaceScreenElement(PalSizedElement* self);

void SetScreenElementSize(PalSizedElement* self, f32 x, f32 y) {
    if (0.0f <= x) {
        self->f234 = x;
    }
    if (0.0f <= y) {
        self->f238 = y;
    }
    PlaceScreenElement(self);
}
