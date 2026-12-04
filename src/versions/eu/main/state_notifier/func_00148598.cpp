// SPDX-License-Identifier: CC0-1.0
// PAL always increments the counter at 0x438 (no D_00275C34 check).
void SetSaveNotifierState(SaveNotifier* self, s32 mode)
{
    if (self->state == mode) return;
    if (mode == 1) {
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
        mode = 2;
        ResetScatterLevels((ScatterController*)g_scatterController);
        StartMemoryCardSave((MemoryCard*)g_memoryCard);
    }
    SetStateNotifierState(self, mode);
}
