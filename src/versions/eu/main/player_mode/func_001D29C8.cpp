// SPDX-License-Identifier: CC0-1.0
// PAL's own definition: restores the mode, resets the camera sub-object and sets the mode's music/state.
const char* GetTextTableEntry(s32 id);

void SelectPowerUp(s32 powerUp)
{
    switch (g_selectedPowerUp) {
    case POWER_UP_ROLL:
        if ((*(Player**)&g_player) == 0)
            goto tail;
        if ((*(Player**)&g_player)->state == PLAYER_STATE_ROLL)
            SetPlayerState((*(Player**)&g_player), 0, -1);
        break;
    case POWER_UP_MINE:
        if ((*(Player**)&g_player) == 0)
            goto tail;
        if (((PlayerHeldObject*)(*(Player**)&g_player)->f1518) != 0) {
            if (IsObjectAttached((BaseObject*)(*(Player**)&g_player)->f1518) != 0)
                FadeOutPlacedObject((Collider*)(((PlayerHeldObject*)(*(Player**)&g_player)->f1518)), 0.5f);
        }
        break;
    }
    if ((*(Player**)&g_player) != 0) {
        g_stepScale = 1.0f;
        if (((PlayerHeldObject*)(*(Player**)&g_player)->contactOwner) != 0) {
            if (IsObjectAttached((BaseObject*)(*(Player**)&g_player)->contactOwner) != 0)
                TakeCountedColliderTouch((CountedCollider*)(*(Player**)&g_player)->contactOwner, (*(Player**)&g_player), 1);
        }
        SetStunActive((*(Player**)&g_player), 0);
        if ((*(Player**)&g_player) != 0) {
            if ((void*)(*(Player**)&g_player) == GetActiveSwitchedCollider())
                g_selectedPowerUp = powerUp;
        }
    }
tail:
    if (powerUp != g_saveData->lastPowerUp && (u32)powerUp < POWER_UP_COUNT) {
        SetScreenElementHoldTime(&g_buttonHintElement, ((*(Player**)&g_player) != 0 && (void*)(*(Player**)&g_player) == GetActiveSwitchedCollider()) ? 3.0f : 8.0f);
        SetScreenElementScale(&g_buttonHintElement, 0.6f);
        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry((s32)g_powerUpLabels[powerUp]));
        g_buttonHintElement.vt->show(&g_buttonHintElement);
        g_saveData->lastPowerUp = powerUp;
    }
}
