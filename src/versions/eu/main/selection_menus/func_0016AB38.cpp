// SPDX-License-Identifier: CC0-1.0
// The hideout's choice screen (SetupCurrentObjectChoices in selection_menus.cpp). PAL: the last
// choice open counts down while the episode before it lacks EPISODE_FLAG_BOSS_BEATEN and its own
// lacks EPISODE_FLAG_VISITED (US looks one episode lower), the start choice falls back one
// episode at most, and Murray's walkers always stand at Bentley's choice.
void SetupCurrentObjectChoices(CurrentPlacedObject* self)
{
    // The walkers of the slots that have a state graph.
    if (self->walkers[0].graph) self->walkers[0].walker = CreateStateWalker((StateGraph*)self->walkers[0].graph, 0, -1, 0);
    if (self->walkers[1].graph) self->walkers[1].walker = CreateStateWalker((StateGraph*)self->walkers[1].graph, 0, -1, 0);
    if (self->walkers[2].graph) self->walkers[2].walker = CreateStateWalker((StateGraph*)self->walkers[2].graph, 0, -1, 0);
    if (self->walkers[3].graph) self->walkers[3].walker = CreateStateWalker((StateGraph*)self->walkers[3].graph, 0, -1, 1);
    // The last episode offered: step back from 5 while neither the boss of the episode before is
    // beaten nor this episode entered.
    self->lastChoice = CHOICE_LAST_EPISODE;
    for (;;) {
        s32 choice = self->lastChoice;
        if (choice < 2) break;
        s32 previous = choice - 1;
        if (g_saveData->episodes[previous].flags & EPISODE_FLAG_BOSS_BEATEN) break;
        if (g_saveData->episodes[choice].flags & EPISODE_FLAG_VISITED) break;
        self->lastChoice = previous;
    }
    // Show the objects of the episodes already entered.
    for (s32 i = 1; i <= self->lastChoice; i++) {
        StateTrigger* levelObject = self->levelObjects[i - 1];
        if (levelObject && (g_saveData->episodes[i].flags & EPISODE_FLAG_VISITED)) levelObject->desc->addToParent(levelObject);
    }
    // The first step sequence still to play whose condition holds: sequence 0 always, 1 to 3 by
    // bit i of the completed goals.
    self->pendingSequence = 0;
    for (s32 i = 0; i < 4; i++) {
        ChoiceSequence* sequence = self->sequences[i];
        if (sequence && *sequence->flagp == 0) {
            s32 holds = 0;
            switch (i) {
            case 0: holds = 1; break;
            case 1: holds = ComputeCompletedGoals() >> 1; holds &= 1; break;
            case 2: holds = ComputeCompletedGoals() >> 2; holds &= 1; break;
            case 3: holds = ComputeCompletedGoals() >> 3; holds &= 1; break;
            }
            if (holds) {
                self->pendingSequence = sequence;
                break;
            }
        }
    }
    // The starting choice: Bentley when a sequence is pending, else the episode just left when it
    // was entered, else the last choice, or the one before it when the last is not yet entered.
    s32 startChoice;
    if (self->pendingSequence) {
        startChoice = CHOICE_MOVIES;
    } else if (g_previousEpisodeIndex != -1 && (g_saveData->episodes[g_previousEpisodeIndex].flags & EPISODE_FLAG_VISITED)) {
        startChoice = g_previousEpisodeIndex;
    } else {
        s32 last = self->lastChoice;
        startChoice = last;
        if ((g_saveData->episodes[last].flags & EPISODE_FLAG_VISITED) == 0) startChoice = last - 1;
    }
    SetCurrentObjectChoice(self, startChoice, CHOICE_KEY_WALK);
    // Walkers 2 and 3 (Murray) stand at Bentley's choice.
    if (self->walkers[2].walker || self->walkers[3].walker) {
        self->walkerChoice = CHOICE_MOVIES;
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
