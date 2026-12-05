// SPDX-License-Identifier: CC0-1.0
// Sets up the choice screen (SetupCurrentObjectChoices in selection_menus.cpp). PAL: the last
// choice open counts down while the record before it lacks 0x20 and its own lacks 1 (US looks one
// record lower), the start choice falls back one record at most, and the walkers always start at
// choice 0.
void SetupCurrentObjectChoices(CurrentPlacedObject* self)
{
    // The walkers of the slots that have a state graph.
    if (self->walkers[0].graph) self->walkers[0].walker = CreateStateWalker((StateGraph*)self->walkers[0].graph, 0, -1, 0);
    if (self->walkers[1].graph) self->walkers[1].walker = CreateStateWalker((StateGraph*)self->walkers[1].graph, 0, -1, 0);
    if (self->walkers[2].graph) self->walkers[2].walker = CreateStateWalker((StateGraph*)self->walkers[2].graph, 0, -1, 0);
    if (self->walkers[3].graph) self->walkers[3].walker = CreateStateWalker((StateGraph*)self->walkers[3].graph, 0, -1, 1);
    // The last choice offered.
    self->lastChoice = 5;
    for (;;) {
        s32 c = self->lastChoice;
        if (c < 2) break;
        s32 d = c - 1;
        if (g_saveData->episodes[d].flags & 0x20) break;
        if (g_saveData->episodes[c].flags & 1) break;
        self->lastChoice = d;
    }
    // Show the objects of the episodes already done.
    for (s32 i = 1; i <= self->lastChoice; i++) {
        StateTrigger* o = self->levelObjects[i - 1];
        if (o && (g_saveData->episodes[i].flags & 1)) o->desc->addToParent(o);
    }
    // The first step sequence still to play whose goal condition holds.
    self->pendingSequence = 0;
    for (s32 i = 0; i < 4; i++) {
        ChoiceSequence* c = self->sequences[i];
        if (c && *c->flagp == 0) {
            s32 v = 0;
            switch (i) {
            case 0: v = 1; break;
            case 1: v = ComputeCompletedGoals() >> 1; v &= 1; break;
            case 2: v = ComputeCompletedGoals() >> 2; v &= 1; break;
            case 3: v = ComputeCompletedGoals() >> 3; v &= 1; break;
            }
            if (v) {
                self->pendingSequence = c;
                break;
            }
        }
    }
    // The starting choice.
    s32 idx;
    if (self->pendingSequence) {
        idx = 0;
    } else if (g_previousEpisodeIndex != -1 && (g_saveData->episodes[g_previousEpisodeIndex].flags & 1)) {
        idx = g_previousEpisodeIndex;
    } else {
        s32 c = self->lastChoice;
        idx = c;
        if ((g_saveData->episodes[c].flags & 1) == 0) idx = c - 1;
    }
    SetCurrentObjectChoice(self, idx, 0);
    // Walkers 2 and 3 stand at choice 0.
    if (self->walkers[2].walker || self->walkers[3].walker) {
        self->walkerChoice = 0;
        if (self->walkers[2].walker) {
            s32 key = g_choiceKeys[self->walkerChoice].walkerKey;
            TeleportStateWalker(self->walkers[2].walker, key);
        }
        if (self->walkers[3].walker) {
            s32 key = g_choiceKeys[self->walkerChoice].walkerKey;
            TeleportStateWalker(self->walkers[3].walker, key);
        }
    }
    PushStackElement(&g_elementStack, &g_selectionCaption);
}
