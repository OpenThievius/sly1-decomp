// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the gauge's fill and its target are at 0x584 and 0x588 (US 0x274, 0x278).

void DecrementMzRubyBossGauge(MzRubyBoss* self)
{
    PalGaugeBar* g = (PalGaugeBar*)&g_gaugeBarElement;
    DecrementGaugeCount((GaugeBar*)&g_gaugeBarElement);
    self->hitsLeft = 2;
    g->fill = g->fillTarget;
}
