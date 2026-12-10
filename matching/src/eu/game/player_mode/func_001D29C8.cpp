// SPDX-License-Identifier: CC0-1.0
// PAL's own definition of SelectPowerUp: the label is the text table's entry (GetTextTableEntry)
// for the id g_powerUpLabels holds, where US holds the text itself.
const char* GetTextTableEntry(s32 id);

void SelectPowerUp(s32 powerUp)
{
    // End what the old power-up was doing: a roll stops, a mine fades out
    switch (g_selectedPowerUp) {
    case POWER_UP_ROLL:
        if (g_player != 0 && g_player->state == PLAYER_STATE_ROLL)
            SetPlayerState(g_player, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
        break;
    case POWER_UP_MINE:
        if (g_player != 0 && g_player->mine != 0) {
            if (IsObjectAttached(g_player->mine) != 0)
                FadeOutPlacedObject(g_player->mine, 0.5f);
        }
        break;
    }
    // The game's speed back to normal, the decoy let go, the stun off
    if (g_player != 0) {
        g_stepScale = 1.0f;
        if (g_player->decoy != 0) {
            if (IsObjectAttached(g_player->decoy) != 0)
                TakeCountedColliderTouch(g_player->decoy, g_player, 1);
        }
        SetStunActive(g_player, 0);
        // Only the player in control keeps a selection
        if (g_player != 0) {
            if ((void*)g_player == GetActiveSwitchedCollider())
                g_selectedPowerUp = powerUp;
        }
    }
    // Show the new label under Triangle, longer when Sly is not in control
    if (powerUp != g_saveData->lastPowerUp && (u32)powerUp < POWER_UP_COUNT) {
        SetScreenElementHoldTime(&g_buttonHintElement, (g_player != 0 && (void*)g_player == GetActiveSwitchedCollider()) ? 3.0f : 8.0f);
        SetScreenElementScale(&g_buttonHintElement, 0.6f);
        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry((s32)g_powerUpLabels[powerUp]));
        g_buttonHintElement.vt->show(&g_buttonHintElement);
        g_saveData->lastPowerUp = powerUp;
    }
}
