// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's HandlePathFollowerNotification: the two tally captions' own counts are at 0x58C (US 0x27C).

void HandlePathFollowerNotification(PathFollower* self, s32 code, CountedNotice* rec)
{
    HandleSwitchedColliderNotification(self, code, rec);
    if (code == OBJECT_NOTIFY_MASKED_BROKEN && rec->kind == TALLY_NOTICE_KIND) {
        if (((CounterCaption*)&g_firstTallyCaption)->own < g_pathFollowerTallyGoal
            && ((CounterCaption*)&g_secondTallyCaption)->own < g_pathFollowerTallyGoal) {
            if (rec->link->owner == self) {
                ((CounterCaption*)&g_firstTallyCaption)->own++;
            } else {
                ((CounterCaption*)&g_secondTallyCaption)->own++;
            }
        }
    }
}
