// SPDX-License-Identifier: CC0-1.0
// PAL always counts the key in EpisodeRecord::keysFound (no g_memoryChecksumFailed check).
void SetTreasureKeyState(TreasureKey* self, s32 state)
{
    if (self->state == state) return;
    if (state == PICKUP_STATE_COLLECTED) {
        LevelRecord* level = g_currentLevel;
        s32 levelFlags = level->flags;
        if ((levelFlags & LEVEL_FLAG_KEY) == 0) {
            level->flags = levelFlags | LEVEL_FLAG_KEY;
            g_currentEpisode->keysFound++;
        }
        g_keyCountCaption.vt->show(&g_keyCountCaption);
        SwitchedCollider* player = (SwitchedCollider*)GetActiveSwitchedCollider();
        if (player != 0) {
            player->desc05()->startEffect(player, 0, self);
        }
        TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, 0);
        state = PICKUP_STATE_GONE;
        ResetAssist(&g_assistController);
        StartMemoryCardSave(&g_memoryCard);
    }
    SetPickupState(self, state);
}
