// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the subject is at 0x588 (US 0x2FC).
void SetBinocucomSubject(PalBinocucomScreen* self, BaseObject* subject) { self->subject = subject; }
