// SPDX-License-Identifier: CC0-1.0
// PAL always counts the key in EpisodeRecord::keysFound (no g_memoryChecksumFailed check).
void SetTreasureKeyState(TreasureKey* self, s32 state)
{
    if (self->state == state) return;
    if (state == 1) {
        LevelRecord* level = g_currentLevel;
        s32 bits = level->flags;
        if ((bits & 2) == 0) {
            level->flags = bits | 2;
            g_currentEpisode->keysFound++;
        }
        g_keyCountCaption.vt->show(&g_keyCountCaption);
        SwitchedCollider* player = (SwitchedCollider*)GetActiveSwitchedCollider();
        if (player != 0) {
            player->desc05()->startEffect(player, 0, self);
        }
        TriggerScriptEvent(self, 2, 0, 0);
        state = 2;
        ResetAssist(&g_assistController);
        StartMemoryCardSave(&g_memoryCard);
    }
    SetPickupState(self, state);
}
