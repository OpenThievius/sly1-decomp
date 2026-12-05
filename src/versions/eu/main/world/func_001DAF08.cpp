// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the two tally captions' own counts are at 0x58C (US 0x27C).

void HandlePathFollowerNotification(PathFollower* self, s32 code, CountedNotice* rec)
{
    HandleSwitchedColliderNotification(self, code, rec);
    if (code == 0xE && rec->kind == 0x426) {
        PalCounterCaption* a = (PalCounterCaption*)&g_firstTallyCaption;
        s32 lim = g_pathFollowerTallyGoal;
        if (a->own < lim) {
            PalCounterCaption* b = (PalCounterCaption*)&g_secondTallyCaption;
            if (b->own < lim) {
                if (rec->link->owner == self) {
                    a->own = a->own + 1;
                } else {
                    b->own = b->own + 1;
                }
            }
        }
    }
}
