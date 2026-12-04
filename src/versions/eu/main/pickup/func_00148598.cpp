// SPDX-License-Identifier: CC0-1.0
// PAL always counts the key in EpisodeRecord::keysFound (no g_memoryChecksumFailed check).
void SetTreasureKeyState(TreasureKey* self, s32 state)
{
    if (self->state == state) return;
    if (state == 1) {
        LevelRecord* fl = g_currentLevel;
        s32 bits = fl->flags;
        if ((bits & 2) == 0) {
            fl->flags = bits | 2;
            g_currentEpisode->keysFound++;
        }
        g_keyCountCaption.vt->show(&g_keyCountCaption);
        SwitchedCollider* r = GetActiveSwitchedCollider();
        if (r != 0) {
            r->desc05()->m4E(r, 0, self);
        }
        TriggerScriptEvent(self, 2, 0, 0);
        state = 2;
        ResetScatterLevels((ScatterController*)g_scatterController);
        StartMemoryCardSave((MemoryCard*)g_memoryCard);
    }
    SetPickupState(self, state);
}
