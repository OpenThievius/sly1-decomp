// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's HandlePathFollowerNotification: the two tally captions' own counts are at 0x58C (US 0x27C).

void HandlePathFollowerNotification(PathFollower* self, s32 code, CountedNotice* rec)
{
    HandleSwitchedColliderNotification(self, code, rec);
    if (code == OBJECT_NOTIFY_MASKED_BROKEN && rec->kind == TALLY_NOTICE_KIND) {
        PalCounterCaption* firstCaption = (PalCounterCaption*)&g_firstTallyCaption;
        s32 goal = g_pathFollowerTallyGoal;
        if (firstCaption->own < goal) {
            PalCounterCaption* secondCaption = (PalCounterCaption*)&g_secondTallyCaption;
            if (secondCaption->own < goal) {
                if (rec->link->owner == self) {
                    firstCaption->own = firstCaption->own + 1;
                } else {
                    secondCaption->own = secondCaption->own + 1;
                }
            }
        }
    }
}
