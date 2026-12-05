// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the gauge's fill and its target are at 0x584 and 0x588 (US 0x274, 0x278).

// Called by a script built-in: lowers the gauge bar's count, sets the boss's hits left to 2 and
// snaps the bar's fill to its target.
void DecrementMzRubyBossGauge(MzRubyBoss* self)
{
    PalGaugeBar* gauge = (PalGaugeBar*)&g_gaugeBarElement;
    DecrementGaugeCount((GaugeBar*)&g_gaugeBarElement);
    self->hitsLeft = 2;
    gauge->fill = gauge->fillTarget;
}
