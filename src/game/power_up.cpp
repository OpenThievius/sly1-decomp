// SPDX-License-Identifier: CC0-1.0
// The file from 0x1D29C8 to 0x1D36F0 (its .rodata from 0x24DB20, its .data from 0x274F38): the
// power-ups Sly selects with L2 and R2 and uses with Triangle (SelectPowerUp, UpdatePowerUps; the
// labels "Dive", "Roll", "Slow", "Mine", "Fast", "Decoy" and "Stun" are its .rodata), the stun,
// and the Decoy power-up's cutout (class 0x4C, include/decoy.h). Its name is ours, after the
// power-ups (include/power_up.h).
#include "common.h"
#include "power_up.h"
#include "vu0.h"
#include "asm_func.h"
#include "decoy.h"
#include "switched_collider.h"
#include "child_group_object.h"
#include "globals.h"
#include "game_progress.h"
#include "pad_record.h"
#include "object_message.h"
#include "screen_element.h"
#include "game_clock.h"
#include "vu0.h"
#include "object_finder.h"
#include "pickup.h"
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
#include "functions/switched_collider.h"
#include "functions/turning_collider.h"
#include "functions/math_helpers.h"
#include "functions/collider.h"
#include "functions/world.h"
#ifdef VERSION_EU
#include "pal_text.h"
#endif

extern f32 g_stepScale;
extern f32 g_frameStep;

void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* object, Vec4* position,
                   f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale, f32* interval, U64P* ambientDistance);
void TakeDecoyHit(Decoy* self, void* v, s32 flag);
void SetStunActive(Player* self, s32 active);
void SelectPowerUp(s32 powerUp);
s32 FindNextUsablePowerUp(PadRecord* self, s32 start, s32 count, s32* table);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// The vault rewards that make each power-up usable (any of them), and its label under Triangle.
s32 g_powerUpRewards[8] = {
    VAULT_REWARD_DIVE | VAULT_REWARD_DIVE_COLLECTION,
    VAULT_REWARD_ROLL | VAULT_REWARD_ELECTRIC_ROLL,
    VAULT_REWARD_SLOW_MOTION | VAULT_REWARD_PERPETUAL_SLOW,
    VAULT_REWARD_MINE,
    VAULT_REWARD_FAST,
    VAULT_REWARD_DECOY,
    VAULT_REWARD_STUN,
    0,
};
#ifdef VERSION_EU
// PAL: the seven labels are text ids, where US has pointers to the strings.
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
const char* g_powerUpLabels[7] = { "&2T&.: Dive", "&2T&.: Roll", "&2T&.: Slow", "&2T&.: Mine", "&2T&.: Fast", "&2T&.: Decoy", "&2T&.: Stun" };
#endif
s32 g_selectedPowerUp = POWER_UP_NONE;
float g_fastTimeRamp[3] = {2.0f, 0.0f, 0.100000001f};
float g_fastTimeScale = 1.5f;
float g_slowTimeScale[2] = {0.25f, 0.0f};
s32 g_decoyLinkIds[4] = { 0x22, 0x152, 0x558, 0 };

// The agents the stun reaches at most.
#define STUN_AGENT_LIMIT 0x100
// SeekAnimationPlayer's mode: the time is added to the player's current time.
#define ANIMATION_SEEK_RELATIVE 1

// The decoy's sound, played when it goes away.
#define DECOY_SOUND_SPENT 0x67
// Beyond this distance from the player the decoy goes away at once.
#define DECOY_RELEASE_DISTANCE 2000.0f

// Selects a power-up (POWER_UP_NONE for none) and shows its label under Triangle. First it ends what
// the old one was doing: a roll stops, a dropped explosive hat fades out, the decoy goes away,
// the game's speed and the stun go back to normal. The selection is stored only while the player
// is the active collider. The label is shown unless it was the last shown (GameProgress::lastPowerUp,
// kept in the save so the selection comes back after a load); it stays 3 seconds, or 8 when
// another collider has the controls. A vault that has just given a page selects its power-up
// that way (ControlVaultDials): only the label shows and lastPowerUp is set, and the selection
// itself is made when Sly has the controls again (SetPlayerTracked selects lastPowerUp).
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
                TakeDecoyHit(g_player->decoy, g_player, 1);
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
#ifdef VERSION_EU
        // PAL's label is the text table's entry for the id g_powerUpLabels holds.
        g_buttonHintElement.vt->setText(&g_buttonHintElement, GetTextTableEntry((s32)g_powerUpLabels[powerUp]));
#else
        g_buttonHintElement.vt->setText(&g_buttonHintElement, g_powerUpLabels[powerUp]);
#endif
        g_buttonHintElement.vt->show(&g_buttonHintElement);
        g_saveData->lastPowerUp = powerUp;
    }
}

// The power-ups each frame: drops the selection when the world no longer allows it, lets L2 and R2
// step to the next usable one unless the current one is busy (a roll, a dive, a decoy, the stun
// or the hat still at work, Sly hurt, the binocucom screen in use), and runs the selected one on
// Triangle: Fast speeds the game up while held, Slow slows it, and Roll, Decoy, Stun and Mine put
// the player in their states. Dive is not run here: ControlPlayer reads its Triangle press.
void UpdatePowerUps(Player* self, PadRecord* pad)
{
    s32 idle;
    // Drop a selection the world no longer allows
    if (g_selectedPowerUp >= 0) {
        if ((g_powerUpRewards[g_selectedPowerUp] & GetUsableVaultRewards()) == 0) {
            SelectPowerUp(POWER_UP_NONE);
            g_saveData->lastPowerUp = POWER_UP_NONE;
        }
    }
    // Whether the selected power-up is idle, so that the selection may change
    switch (g_selectedPowerUp) {
    case POWER_UP_NONE:
        idle = 1;
        break;
    case POWER_UP_SLOW:
    case POWER_UP_FAST:
        // Idle once the game's speed is back to normal
        idle = AreFloatsNearlyEqual(g_stepScale, 1.0f, 0.0001f);
        break;
    case POWER_UP_ROLL:
        idle = 0;
        if (g_player == 0 || g_player->state != PLAYER_STATE_ROLL) {
            idle = 1;
        }
        break;
    case POWER_UP_DIVE:
        idle = 0;
        if (g_player == 0) {
            idle = 1;
            break;
        }
        {
            // Busy diving, on the ground or in the air to collect
            s32 state = g_player->state;
            if (state == PLAYER_STATE_DIVE) {
                break;
            }
            if (state == PLAYER_STATE_AIR && g_player->subState == PLAYER_SUBSTATE_DIVE_COLLECTION) {
                break;
            }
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
    // Nothing changes while Sly is hurt or the binocucom screen is in use
    if (g_player != 0 && g_player->state == PLAYER_STATE_HURT) {
        idle = 0;
    }
    if (g_binocucomScreen.mode != 0) {
        idle = 0;
    }
    // L2 and R2 step to the next usable power-up; clearing lastPowerUp first always shows its label
    if (idle && (pad->pressed & (PAD_BUTTON_L2 | PAD_BUTTON_R2))) {
        s32 next = FindNextUsablePowerUp(pad, g_selectedPowerUp, POWER_UP_COUNT, g_powerUpRewards);
        g_saveData->lastPowerUp = POWER_UP_NONE;
        SelectPowerUp(next);
    }
    // Run the selected power-up on Triangle
    switch (g_selectedPowerUp) {
    // Held Triangle runs the game fast; let go, the speed eases back to normal
    case POWER_UP_FAST:
        if (g_binocucomScreen.state == BINOCUCOM_STATE_FRAMED_CAPTION) {
            self->speedUpAmount = 0.0f;
        } else if (pad->buttons & PAD_BUTTON_TRIANGLE) {
            self->speedUpAmount = 1.0f;
        } else {
            self->speedUpAmount = ApproachValueWithRamp(self->speedUpAmount, 0.0f, g_frameStep, (RampProfile*)g_fastTimeRamp, 0);
        }
        g_stepScale = self->speedUpAmount * g_fastTimeScale + (1.0f - self->speedUpAmount);
        break;
    // A press in the air slows the game until Sly lands (SetPlayerState) or jumps again without
    // Triangle held (ControlPlayer); on the ground, holding Triangle slows it only with the
    // Perpetual Slow Motion page, and with it the slow lasts past the landing while Triangle is held
    case POWER_UP_SLOW:
        // Not while a menu or a scene has the pad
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
    // Triangle rolls from standing, running or the air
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
        if ((u32)self->state < PLAYER_STATE_AIR && (pad->pressed & PAD_BUTTON_TRIANGLE) && self->decoy != 0) {
            ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
            SetPlayerState(self, PLAYER_STATE_DECOY, PLAYER_SUBSTATE_NONE);
        }
        break;
    case POWER_UP_STUN:
        if ((u32)self->state < PLAYER_STATE_AIR) {
            if (pad->pressed & PAD_BUTTON_TRIANGLE) {
                ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
                SetPlayerState(self, PLAYER_STATE_STUN, PLAYER_SUBSTATE_NONE);
            }
        }
        // The stun wears off after 3 seconds
        if (self->stunActive != 0 && 3.0f < g_gameClock.time - self->stunTime) {
            SetStunActive(self, 0);
        }
        break;
    case POWER_UP_MINE:
        if ((u32)self->state < PLAYER_STATE_AIR && (pad->pressed & PAD_BUTTON_TRIANGLE) && self->mine != 0) {
            ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
            // With a mine out, Triangle turns Sly toward it and sets it off; else it drops one
            if (IsObjectAttached(self->mine)) {
                Vec4 offset;
                Vu0::Q(offset) = Vu0::Sub(Vu0::Q(self->mine->worldPos), Vu0::Q(self->worldPos));
                self->heading = ArctangentOfRatio(offset.y, offset.x);
                TurnColliderTowardHeading(self);
                SetPlayerState(self, PLAYER_STATE_MINE, PLAYER_SUBSTATE_MINE_DETONATE);
            } else {
                SetPlayerState(self, PLAYER_STATE_MINE, PLAYER_SUBSTATE_MINE_DROP);
            }
        }
        break;
    }
}

// Steps the selection back (L2) or forward (R2), wrapping, to the next power-up whose rewards
// (table) Sly has and the world allows; returns start when no step is asked for or none is usable.
s32 FindNextUsablePowerUp(PadRecord* self, s32 start, s32 count, s32* table)
{
    s32 step;
    s32 left;
    s32 idx;

    if ((self->pressed & (PAD_BUTTON_L2 | PAD_BUTTON_R2)) == 0) {
        return start;
    }
    step = (self->pressed & PAD_BUTTON_L2) ? -1 : 1;
    ClearPadPressedBits(self, PAD_BUTTON_L2 | PAD_BUTTON_R2);
    idx = start;
    left = count;
    do {
        if (--left < 0) {
            return start;
        }
        idx += step;
        if (idx < 0) {
            idx = count - 1;
        } else if (idx >= count) {
            idx = 0;
        }
    } while (!(GetUsableVaultRewards() & table[idx]));
    return idx;
}

// Turns the stun on (active nonzero) or off, once per change: the state animation of every agent
// in the world (attached or not, up to STUN_AGENT_LIMIT) stops where it is, or runs on again, and
// the time is stamped. While it is on, guards keep their state (SettleAgentState) and their
// facing (IsAgentFacingBlocked), and Muggshot, while chasing, neither aims nor fires [inference:
// the Stun page freezing them]. The script built-in SetScriptStunActive turns it on (the stun
// clip's script, stunAnim [inference]); UpdatePowerUps turns it off after 3 seconds, SelectPowerUp
// at once.
void SetStunActive(Player* self, s32 active)
{
    void* agents[STUN_AGENT_LIMIT];
    if (active == self->stunActive) {
        return;
    }
    s32 count = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD | OBJECT_SEARCH_UNATTACHED, CLASS_AGENT, 0, STUN_AGENT_LIMIT, agents);
    for (s32 i = 0; i < count; i++) {
        Agent* agent = (Agent*)agents[i];
        if (agent->statePlayer != 0) {
            // Stay at the current time, stopped (speed 0) or running again (speed 1)
            SeekAnimationPlayer(agent->statePlayer, ANIMATION_SEEK_RELATIVE, 0.0f, active != 0 ? 0.0f : 1.0f);
        }
    }
    self->stunActive = active;
    self->stunTime = g_gameClock.time;
}

// Slot 16 of the decoy: starts the placed object, resolves its link (spentListener) and takes it
// out of its parent's list (slot 3): it waits out of the world until the decoy clip sets it out.
void StartDecoy(Decoy* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 1, (ObjectLink*)g_decoyLinkIds);
    self->desc->removeFromParent(self);
}

// The decoy takes a hit: unless forced it sends notice OBJECT_NOTIFY_HIT and counts one off,
// returning while hits are left; spent or forced (Sly's own hit, a new decoy, another power-up,
// Sly too far away) it tells spentListener, plays its sound, raises script event 2 and takes the
// decoy out of the world (slot 3).
void TakeDecoyHit(Decoy* self, void* hitter, s32 forced)
{
    if (forced == 0) {
        HitNotice notice;
        notice.source = (PlacedObject*)hitter;
        notice.receiver = self;
        self->desc->sendNotification(self, OBJECT_NOTIFY_HIT, &notice);
        self->hitsLeft = self->hitsLeft - 1;
        if (self->hitsLeft > 0) {
            return;
        }
    }
    SendEmptyMessage(self->spentListener);
    StartSoundEffect(DECOY_SOUND_SPENT, 0, 0, &self->worldPos, 4000.0f, 750.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    TriggerScriptEvent(self, SCRIPT_EVENT_ACTIVATED, 0, 0);
    self->desc->removeFromParent(self);
}

// Per-frame update of the decoy: updates it as a collider, then takes it down at once when the
// player is more than DECOY_RELEASE_DISTANCE away, or, once set out (no parent), counts a hit from
// the first object in its contacts (a guard or Sly bumping it), and frees the contact chain.
void UpdateDecoy(Decoy* self, f32 dt)
{
    UpdateCollider(self, dt);
    if (g_player != 0 && DECOY_RELEASE_DISTANCE < Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(g_player->worldPos))))) {
        TakeDecoyHit(self, g_player, 1);
    } else if (self->parent == 0) {
        BodyContact* contact = self->contacts;
        if (contact != 0) {
            // The contact's other end
            s32 other = self->root == contact->end[0].body;
            TakeDecoyHit(self, contact->end[other].part, 0);
        }
    }
    FreePooledContactChain(self->world, self->contacts);
    self->contacts = 0;
}

// Slot 28 of the decoy: steps the collider and, once set out (no parent), steers it back toward
// upright, so the cutout stands up again after a knock.
void StepDecoy(Decoy* self, f32 dt)
{
    StepCollider(self, dt);
    if (self->parent == 0) {
        Mat3 upright;
        RotateMatrixUpright(&self->rot, 0, &upright);
        SteerColliderTowardRotation(self, &upright, self->rotationSpring->gains, &g_zeroVector, self->spinSpring->gains, dt);
    }
}

// Slot 63 (collectContacts) of the decoy: sorts its body's contacts by the other part's
// mode into its contact chain (ExtractContactsByPartMode).
void CollectDecoyContacts(Decoy* self)
{
    ExtractContactsByPartMode(self, &self->contacts);
}

// Slot 45 of the decoy: handles the object event and, when it does damage
// (OBJECT_EVENT_FLAG_DAMAGE), takes a hit from its source (forced, so the decoy goes at once, when
// the source's root is the player) and frees its contact chain.
s32 HandleDecoyEvent(Decoy* self, ObjectEvent* ev)
{
    s32 handled = HandleObjectEvent(self, ev);
    if (handled != 0 && (ev->eventFlags & OBJECT_EVENT_FLAG_DAMAGE)) {
        PlacedObject* source = ev->source;
        PlacedObject* root;
        // The source's own root, or its parent's when it is not a placed object
        if (source->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            root = source->root;
        } else {
            root = ((PlacedObject*)source->parent)->root;
        }
        TakeDecoyHit(self, ev->source, root == g_player);
        FreePooledContactChain(self->world, self->contacts);
        self->contacts = 0;
    }
    return handled;
}

struct FrameDescHolder;
struct FrameSourceDesc { u8 pad00[0x1C]; void (*getFrame)(FrameDescHolder* self, Mat3* out); };
struct FrameDescHolder { FrameSourceDesc* desc; };

// Slot 19 of the decoy: with a matrix attachment, rotates the attached frame by its own
// and transforms its mesh into world space; without one, the plain collider frame.
void ComputeDecoyWorldFrame(Decoy* self)
{
    if (self->matrixAttachment != 0) {
        Mat3 world;
        Mat3 frame;
        Mat3 copyA;
        Mat3 copyB;
        ComputePlacedObjectWorldFrame(self);
        FrameDescHolder* src = (FrameDescHolder*)self->matrixAttachment;
        src->desc->getFrame(src, &frame);
        u128 row0 = Vu0::RotateUntied(self->worldRot, Vu0::Q(frame.r[0]));
        u128 row1 = Vu0::RotateUntied(self->worldRot, Vu0::Q(frame.r[1]));
        u128 row2 = Vu0::RotateUntied(self->worldRot, Vu0::Q(frame.r[2]));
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

// Slot 13 of the decoy: placed object handling, and on kind 10 it records a contact with
// the message's object in its contact chain.
void HandleDecoyNotification(Decoy* self, s32 kind, ObjectMessage* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == OBJECT_NOTIFY_CONTACT_BEGAN) {
        CreatePooledContact(self, (Collider*)msg->kind, &self->worldPos, &g_unitZVector, 0.0f, 10, 0, 0, &self->contacts);
    }
}
