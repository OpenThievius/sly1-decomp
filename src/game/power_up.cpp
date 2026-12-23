// SPDX-License-Identifier: CC0-1.0
// The power-ups Sly selects with L2 and R2 and uses with Triangle, and two of them in full: the stun, which
// stops every guard, and the decoy, a cutout of Sly for the guards to attack.
#include "common.h"
#include "power_up.h"
#include "player_state.h"
#include "vu0.h"
#include "decoy.h"
#include "controllable.h"
#include "explosive.h"
#include "game_progress.h"
#include "pad_record.h"
#include "object_message.h"
#include "screen_element.h"
#include "game_clock.h"
#include "object_finder.h"
#include "level_data_ids.h"
#include "object_event.h"
#include "hit_request.h"
#include "class_id.h"
#include "functions/base_object.h"
#include "functions/collider_contact.h"
#include "functions/effect_spawner.h"
#include "functions/game_progress.h"
#include "functions/matrix.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/controllable.h"
#include "functions/character.h"
#include "functions/math_helpers.h"
#include "functions/collider.h"
#include "functions/world.h"
#include "pose_source.h"
#include "animation.h"
#ifdef VERSION_EU
#include "pal_text.h"
#endif
#include "functions/sound_system.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/power_up.h"
#include "functions/screen_element.h"
#include "functions/screen_element_set.h"
#include "sound_effect_id.h"

// The vault rewards that make each power-up usable, by PowerUp.
s32 g_powerUpRewards[] = {
    VAULT_REWARD_DIVE | VAULT_REWARD_DIVE_COLLECTION,
    VAULT_REWARD_ROLL | VAULT_REWARD_ELECTRIC_ROLL,
    VAULT_REWARD_SLOW_MOTION | VAULT_REWARD_PERPETUAL_SLOW,
    VAULT_REWARD_MINE,
    VAULT_REWARD_FAST,
    VAULT_REWARD_DECOY,
    VAULT_REWARD_STUN,
    0,
};
// The labels, by PowerUp; PAL's are the ids of texts.
#ifdef VERSION_EU
const char* g_powerUpLabels[7] = {
    (const char*)(PAL_TEXT_POWER_UP_LABELS + POWER_UP_DIVE),
    (const char*)(PAL_TEXT_POWER_UP_LABELS + POWER_UP_ROLL),
    (const char*)(PAL_TEXT_POWER_UP_LABELS + POWER_UP_SLOW),
    (const char*)(PAL_TEXT_POWER_UP_LABELS + POWER_UP_MINE),
    (const char*)(PAL_TEXT_POWER_UP_LABELS + POWER_UP_FAST),
    (const char*)(PAL_TEXT_POWER_UP_LABELS + POWER_UP_DECOY),
    (const char*)(PAL_TEXT_POWER_UP_LABELS + POWER_UP_STUN)
};
#else
const char* g_powerUpLabels[] = { "&2T&.: Dive", "&2T&.: Roll", "&2T&.: Slow", "&2T&.: Mine", "&2T&.: Fast",
                                 "&2T&.: Decoy", "&2T&.: Stun" };
#endif
s32 g_selectedPowerUp = POWER_UP_NONE;
RampProfileHead g_fastTimeRamp = { 2.0f, 0.0f, 0.1f };
f32 g_fastTimeScale = 1.5f;
f32 g_slowTimeScale[] = { 0.25f, 0.0f }; // the second is unused
ObjectLink g_decoyLinks[] = {
    { OBJECT_LINK_SEARCH_UNATTACHED | OBJECT_LINK_OPTIONAL, DECOY_SPENT_EFFECT_ID, offsetof(Decoy, spentEffect) }
};

#define STUN_AGENT_LIMIT 256

// The decoy goes away when Sly is farther from it than this.
#define DECOY_RELEASE_DISTANCE 2000.0f

// Ends the power-up in use, selects another and shows its label. While Sly is not in control only the label
// shows; he gets the power-up once he is back in control (HandlePlayerActivation).
void SelectPowerUp(s32 powerUp)
{
    switch (g_selectedPowerUp) {
    case POWER_UP_ROLL:
        if (g_player && g_player->state == PLAYER_STATE_ROLL) {
            SetPlayerState(g_player, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
        }
        break;
    case POWER_UP_MINE:
        if (g_player && g_player->mine) {
            if (IsObjectAttached(g_player->mine)) {
                FadeOutPlacedObject(g_player->mine, 0.5f);
            }
        }
        break;
    }
    if (g_player) {
        g_stepScale = 1.0f;
        if (g_player->decoy) {
            if (IsObjectAttached(g_player->decoy)) {
                TakeDecoyHit(g_player->decoy, g_player, 1);
            }
        }
        SetStunActive(g_player, 0);
        if (g_player) {
            if (g_player == GetActiveControllable()) {
                g_selectedPowerUp = powerUp;
            }
        }
    }
    if (powerUp != g_saveData->lastPowerUp && (u32)powerUp < POWER_UP_COUNT) {
        SetScreenElementHoldTime(&g_buttonHintElement, (g_player && g_player == GetActiveControllable()) ? 3.0f : 8.0f);
        SetScreenElementScale(&g_buttonHintElement, 0.6f);
#ifdef VERSION_EU
        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry((s32)g_powerUpLabels[powerUp]));
#else
        g_buttonHintElement.vt->setText(&g_buttonHintElement, g_powerUpLabels[powerUp]);
#endif
        g_buttonHintElement.vt->show(&g_buttonHintElement);
        g_saveData->lastPowerUp = powerUp;
    }
}

// Returns whether Sly is on his feet and free to use the decoy, the stun or the mine.
static inline s32 CanStartGroundPowerUp(Player* self)
{
    return self->state == PLAYER_STATE_STAND || self->state == PLAYER_STATE_RUN;
}

// Lets L2 and R2 change the selection while the selected power-up is idle, and Triangle use it. ControlPlayer
// does the dive.
void UpdatePowerUps(Player* self, PadRecord* pad)
{
    s32 idle;
    // Some levels do not allow every reward
    if (g_selectedPowerUp >= 0 && (g_powerUpRewards[g_selectedPowerUp] & GetUsableVaultRewards()) == 0) {
        SelectPowerUp(POWER_UP_NONE);
        g_saveData->lastPowerUp = POWER_UP_NONE;
    }
    switch (g_selectedPowerUp) {
    case POWER_UP_NONE:
        idle = 1;
        break;
    case POWER_UP_SLOW:
    case POWER_UP_FAST:
        idle = AreFloatsNearlyEqual(g_stepScale, 1.0f, 0.0001f);
        break;
    case POWER_UP_ROLL:
        idle = 0;
        if (!g_player || g_player->state != PLAYER_STATE_ROLL) {
            idle = 1;
        }
        break;
    case POWER_UP_DIVE:
        idle = 0;
        if (!g_player) {
            idle = 1;
            break;
        }
        if (g_player->state == PLAYER_STATE_DIVE) {
            break;
        }
        if (g_player->state == PLAYER_STATE_AIR && g_player->subState == PLAYER_SUBSTATE_DIVE_COLLECTION) {
            break;
        }
        idle = 1;
        break;
    case POWER_UP_DECOY:
        idle = g_player->state != PLAYER_STATE_DECOY;
        break;
    case POWER_UP_STUN:
        idle = 0;
        if (g_player->state != PLAYER_STATE_STUN) {
            idle = g_player->stunActive == 0;
        }
        break;
    case POWER_UP_MINE:
        idle = g_player->state != PLAYER_STATE_MINE;
        break;
    }
    if (g_player && g_player->state == PLAYER_STATE_HURT) {
        idle = 0;
    }
    if (g_binocucomScreen.mode != SCREEN_ELEMENT_MODE_HIDDEN) {
        idle = 0;
    }
    if (idle && (pad->pressed & (PAD_BUTTON_L2 | PAD_BUTTON_R2))) {
        s32 next = FindNextUsablePowerUp(pad, g_selectedPowerUp, POWER_UP_COUNT, g_powerUpRewards);
        g_saveData->lastPowerUp = POWER_UP_NONE; // so that the label shows even if it is the same one
        SelectPowerUp(next);
    }
    switch (g_selectedPowerUp) {
    // The game runs fast while Triangle is held, and then slows down again
    case POWER_UP_FAST:
        if (g_binocucomScreen.state == BINOCUCOM_STATE_FRAMED_CAPTION) {
            self->speedUpAmount = 0.0f;
        } else if (pad->buttons & PAD_BUTTON_TRIANGLE) {
            self->speedUpAmount = 1.0f;
        } else {
            self->speedUpAmount = ApproachValueWithRamp(self->speedUpAmount, 0.0f, g_gameClock.step, &g_fastTimeRamp, NULL);
        }
        g_stepScale = self->speedUpAmount * g_fastTimeScale + (1.0f - self->speedUpAmount);
        break;
    // Pressed in the air, it lasts until Sly lands (SetPlayerState). The Perpetual Slow Motion page lets him
    // use it on the ground too, while Triangle is held
    case POWER_UP_SLOW:
        if (g_padSelectFlags & (PAD_SELECT_MENU | PAD_SELECT_SCENE)) {
            self->slowMotionOn = 0;
        } else if (g_binocucomScreen.state == BINOCUCOM_STATE_FRAMED_CAPTION) {
            self->slowMotionOn = 0;
        } else if (self->state == PLAYER_STATE_AIR) {
            if (pad->pressed & PAD_BUTTON_TRIANGLE) {
                ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
                self->slowMotionOn = 1;
            }
        } else if (pad->buttons & PAD_BUTTON_TRIANGLE) {
            if (GetUsableVaultRewards() & VAULT_REWARD_PERPETUAL_SLOW) {
                self->slowMotionOn = 1;
            } else {
                self->slowMotionOn = 0;
            }
        } else {
            self->slowMotionOn = 0;
        }
        if (self->slowMotionOn != 0) {
            g_stepScale = g_slowTimeScale[0];
        } else {
            g_stepScale = 1.0f;
        }
        break;
    case POWER_UP_ROLL:
        switch (self->state) {
        case PLAYER_STATE_STAND:
        case PLAYER_STATE_RUN:
        case PLAYER_STATE_AIR:
            if (pad->pressed & PAD_BUTTON_TRIANGLE) {
                ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
                if (self->groundContact != 0) {
                    SetPlayerState(self, PLAYER_STATE_ROLL, PLAYER_SUBSTATE_ROLL);
                } else {
                    SetPlayerState(self, PLAYER_STATE_ROLL, PLAYER_SUBSTATE_ROLL_AIRBORNE);
                }
            }
        }
        break;
    case POWER_UP_DECOY:
        if (CanStartGroundPowerUp(self) && (pad->pressed & PAD_BUTTON_TRIANGLE) && self->decoy) {
            ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
            SetPlayerState(self, PLAYER_STATE_DECOY, PLAYER_SUBSTATE_NONE);
        }
        break;
    case POWER_UP_STUN:
        if (CanStartGroundPowerUp(self) && (pad->pressed & PAD_BUTTON_TRIANGLE)) {
            ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
            SetPlayerState(self, PLAYER_STATE_STUN, PLAYER_SUBSTATE_NONE);
        }
        if (self->stunActive != 0 && g_gameClock.time - self->stunTime > 3.0f) {
            SetStunActive(self, 0);
        }
        break;
    case POWER_UP_MINE:
        if (CanStartGroundPowerUp(self) && (pad->pressed & PAD_BUTTON_TRIANGLE) && self->mine) {
            ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
            // The first press puts the mine down, the second sets it off
            if (IsObjectAttached(self->mine)) {
                Vec4 offset;
                Vu0::Q(offset) = Vu0::Sub(Vu0::Q(self->mine->worldPos), Vu0::Q(self->worldPos));
                self->heading = ArctangentOfRatio(offset.y, offset.x);
                TurnCharacterTowardHeading(self);
                SetPlayerState(self, PLAYER_STATE_MINE, PLAYER_SUBSTATE_MINE_DETONATE);
            } else {
                SetPlayerState(self, PLAYER_STATE_MINE, PLAYER_SUBSTATE_MINE_DROP);
            }
        }
        break;
    }
}

// Returns the next power-up after start that Sly can use, going back for L2 and forward for R2, or start itself
// if there is no other. rewards holds the vault rewards that make each one usable.
s32 FindNextUsablePowerUp(PadRecord* pad, s32 start, s32 count, s32* rewards)
{
    if ((pad->pressed & (PAD_BUTTON_L2 | PAD_BUTTON_R2)) == 0) {
        return start;
    }
    s32 step = (pad->pressed & PAD_BUTTON_L2) ? -1 : 1;
    ClearPadPressedBits(pad, PAD_BUTTON_L2 | PAD_BUTTON_R2);
    s32 powerUp = start;
    s32 left = count;
    do {
        if (--left < 0) {
            return start;
        }
        powerUp += step;
        if (powerUp < 0) {
            powerUp = count - 1;
        } else if (powerUp >= count) {
            powerUp = 0;
        }
    } while (!(GetUsableVaultRewards() & rewards[powerUp]));
    return powerUp;
}

// Stops every agent of the world in the middle of its clip, or lets them all go on. A stunned one also keeps
// its state and its heading (SettleAgentState, IsAgentFacingBlocked).
void SetStunActive(Player* self, s32 active)
{
    Agent* agents[STUN_AGENT_LIMIT];
    if (active == self->stunActive) {
        return;
    }
    s32 count = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD | OBJECT_SEARCH_UNATTACHED, CLASS_AGENT,
                                     NULL, STUN_AGENT_LIMIT, agents);
    for (s32 i = 0; i < count; i++) {
        Agent* agent = agents[i];
        if (agent->statePlayer) {
            SeekAnimationPlayer(agent->statePlayer, ANIM_SEEK_RELATIVE, 0.0f, active != 0 ? 0.0f : 1.0f);
        }
    }
    self->stunActive = active;
    self->stunTime = g_gameClock.time;
}

// The decoy waits out of the world until Sly puts it down.
void StartDecoy(Decoy* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_decoyLinks), g_decoyLinks);
    self->desc->removeFromParent(self);
}

// Counts a hit on the decoy and takes it away after the last one, or at once if forced.
void TakeDecoyHit(Decoy* self, PlacedObject* hitter, s32 forced)
{
    if (forced == 0) {
        HitNotice notice;
        notice.source = hitter;
        notice.receiver = self;
        self->desc->sendNotification(self, OBJECT_NOTIFY_HIT, &notice);
        self->hitsLeft--;
        if (self->hitsLeft > 0) {
            return;
        }
    }
    TriggerEffect(self->spentEffect);
    StartSoundEffect(SOUND_EFFECT_DECOY_SPENT, NULL, NULL, &self->worldPos, 4000.0f, 750.0f, 1.0f, 0.0f, 0.0f, NULL, NULL);
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, NULL);
    self->desc->removeFromParent(self);
}

// Takes the decoy away when Sly leaves it behind. Bumping into a decoy that is set out counts as hitting it.
void UpdateDecoy(Decoy* self, f32 dt)
{
    UpdateCollider(self, dt);
    if (g_player && Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos),
                                                      Vu0::Q(g_player->worldPos)))) > DECOY_RELEASE_DISTANCE) {
        TakeDecoyHit(self, g_player, 1);
    } else if (!self->parent) {
        BodyContact* contact = self->contacts;
        if (contact) {
            s32 other = self->root == contact->end[0].body;
            TakeDecoyHit(self, contact->end[other].part, 0);
        }
    }
    FreePooledContactChain(self->world, self->contacts);
    self->contacts = NULL;
}

// Turns a decoy that is set out upright again after a knock.
void StepDecoy(Decoy* self, f32 dt)
{
    StepCollider(self, dt);
    if (!self->parent) {
        Mat3 upright;
        RotateMatrixUpright(&self->rot, NULL, &upright);
        SteerColliderTowardRotation(self, &upright, self->rotationSpring->gains, &g_zeroVector, self->spinSpring->gains, dt);
    }
}

void CollectDecoyContacts(Decoy* self)
{
    ExtractContactsByPartMode(self, &self->contacts);
}

// One hit from Sly takes the decoy away.
s32 HandleDecoyObjectEvent(Decoy* self, ObjectEvent* ev)
{
    s32 handled = HandleColliderObjectEvent(self, ev);
    if (handled != 0 && (ev->eventFlags & OBJECT_EVENT_FLAG_DAMAGE)) {
        PlacedObject* source = ev->source;
        PlacedObject* root;
        if (source->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            root = source->root;
        } else {
            root = source->parent->root;
        }
        TakeDecoyHit(self, ev->source, root == g_player);
        FreePooledContactChain(self->world, self->contacts);
        self->contacts = NULL;
    }
    return handled;
}

// Also stretches the decoy's mesh when an animation scales it (scaleSource).
void ComputeDecoyWorldFrame(Decoy* self)
{
    if (self->scaleSource) {
        Mat3 world;
        Mat3 frame;
        Mat3 copyA;
        Mat3 copyB;
        ComputePlacedObjectWorldFrame(self);
        PoseSource* src = self->scaleSource;
        src->vt->getScaleMatrix(src, &frame);
        u128 row0 = Vu0::Rotate(self->worldRot, Vu0::Q(frame.r[0]));
        u128 row1 = Vu0::Rotate(self->worldRot, Vu0::Q(frame.r[1]));
        u128 row2 = Vu0::RotateXyz(self->worldRot, Vu0::Q(frame.r[2]));
        Vu0::Q(copyB.r[0]) = row0;
        Vu0::Q(copyA.r[0]) = row0;
        Vu0::Q(copyB.r[1]) = row1;
        Vu0::Q(copyA.r[1]) = row1;
        Vu0::Q(copyB.r[2]) = row2;
        Vu0::Q(copyA.r[2]) = row2;
        Vu0::Q(world.r[0]) = row0;
        Vu0::Q(world.r[1]) = row1;
        Vu0::Q(world.r[2]) = row2;
        TransformMeshToWorld(&self->mesh, &self->meshCopy, Vu0::Vec::Of(self->worldPos), &world);
    } else {
        ComputeColliderWorldFrame(self);
    }
}

// Counts getting into a liquid as a contact too.
void HandleDecoyNotification(Decoy* self, s32 kind, ObjectNotice* notice)
{
    HandlePlacedObjectNotification(self, kind, notice);
    if (kind == OBJECT_NOTIFY_CONTACT_BEGAN) {
        CreatePooledContact(self, notice->source, &self->worldPos, &g_unitZVector, 0.0f, CONTACT_KIND_ONE_SIDED,
                            NULL, NULL, &self->contacts);
    }
}
