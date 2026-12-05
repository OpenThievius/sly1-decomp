// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "power_up.h"
#include "vu0.h"
#include "asm_func.h"
#include "counted_collider.h"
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
#include "functions/warp_menu.h"
#include "functions/collider.h"

typedef u64 Qword128 __attribute__((mode(TI)));

extern f32 g_stepScale;
extern f32 g_frameStep;

void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* object, Vec4* position,
                   f32 farRange, f32 nearRange, f32 volume, f32 pitch, f32 dopplerScale, f32* interval, U64P* ambientDistance);
void TakeCountedColliderTouch(CountedCollider* self, void* v, s32 flag);
void SetStunActive(Player* self, s32 active);
void SelectPowerUp(s32 powerUp);
s32 FindNextUsablePowerUp(PadRecord* self, s32 start, s32 count, s32* table);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
void TransformMeshToWorld(CollisionMesh* mesh, CollisionMesh* out, Qword128 position, Mat3* rotation);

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
const char* g_powerUpLabels[7] = { "&2T&.: Dive", "&2T&.: Roll", "&2T&.: Slow", "&2T&.: Mine", "&2T&.: Fast", "&2T&.: Decoy", "&2T&.: Stun" };
s32 g_selectedPowerUp = POWER_UP_NONE;
float g_fastTimeRamp[3] = {2.0f, 0.0f, 0.100000001f};
float g_fastTimeScale = 1.5f;
float g_slowTimeScale[2] = {0.25f, 0.0f};
s32 g_countedColliderLinkIds[4] = { 0x22, 0x152, 0x558, 0 };

// The agents the stun reaches at most.
#define STUN_AGENT_LIMIT 0x100
// SeekAnimationPlayer's mode: the time is added to the player's current time.
#define ANIMATION_SEEK_RELATIVE 1

// The counted collider's notifications, sound and script event.
#define COUNTED_NOTIFY_HIT_NOTICE 0x17  // a touch counted, to the listeners (a HitNotice)
#define COUNTED_NOTIFY_TOUCHED 10       // an object touched it (the message's kind word)
#define COUNTED_SOUND_SPENT 0x67        // played when the last touch is taken
#define COUNTED_SCRIPT_EVENT_SPENT 2    // raised when the last touch is taken
// Beyond this distance from the player the counted collider is spent at once.
#define COUNTED_RELEASE_DISTANCE 2000.0f

// Selects a power-up (POWER_UP_NONE for none) and shows its label under Triangle. First it ends what
// the old one was doing: a roll stops, a mine fades out, the decoy is let go, the game's
// speed and the stun go back to normal. The selection is stored only while the player is the
// active collider. The label is shown unless it was the last shown (GameProgress::lastPowerUp, kept
// in the save so the selection comes back after a load).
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
        g_buttonHintElement.vt->setText(&g_buttonHintElement, g_powerUpLabels[powerUp]);
        g_buttonHintElement.vt->show(&g_buttonHintElement);
        g_saveData->lastPowerUp = powerUp;
    }
}

// The power-ups each frame: drops the selection when the world no longer allows it, lets L2 and R2
// step to the next usable one unless the current one is busy (a roll, a dive, a decoy, the stun
// or the hat still at work, the player dying, a text box open), and runs the selected one on
// Triangle: Fast eases the game's speed up while held, Slow slows it, and Roll, Decoy, Stun and
// Mine put the player in their states.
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
    // Nothing changes while Sly is hurt or a text box is open
    if (g_player != 0 && g_player->state == PLAYER_STATE_HURT) {
        idle = 0;
    }
    if (g_binocucomScreen.mode != 0) {
        idle = 0;
    }
    // L2 and R2 step to the next usable power-up
    if (idle && (pad->flags & (PAD_BUTTON_L2 | PAD_BUTTON_R2))) {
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
    // A press in the air slows the game until Sly is out of the air; on the ground, holding
    // Triangle slows it only with the perpetual slow reward
    case POWER_UP_SLOW:
        // Not while a menu or a scene has the pad
        if (g_padSelectFlags & (PAD_SELECT_MENU | PAD_SELECT_CONTROLS_ONLY)) {
            self->slowDownHeld = 0;
        } else if (g_binocucomScreen.state == BINOCUCOM_STATE_FRAMED_CAPTION) {
            self->slowDownHeld = 0;
        } else if (self->state == PLAYER_STATE_AIR) {
            if (pad->flags & PAD_BUTTON_TRIANGLE) {
                ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
                self->slowDownHeld = 1;
            }
        } else if (pad->buttons & PAD_BUTTON_TRIANGLE) {
            if (GetUsableVaultRewards() & VAULT_REWARD_PERPETUAL_SLOW) {
                self->slowDownHeld = 1;
            } else {
                self->slowDownHeld = 0;
            }
        } else {
            self->slowDownHeld = 0;
        }
        if (self->slowDownHeld != 0) {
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
            if (pad->flags & PAD_BUTTON_TRIANGLE) {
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
        if ((u32)self->state < PLAYER_STATE_AIR && (pad->flags & PAD_BUTTON_TRIANGLE) && self->decoy != 0) {
            ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
            SetPlayerState(self, PLAYER_STATE_DECOY, PLAYER_SUBSTATE_NONE);
        }
        break;
    case POWER_UP_STUN:
        if ((u32)self->state < PLAYER_STATE_AIR) {
            if (pad->flags & PAD_BUTTON_TRIANGLE) {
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
        if ((u32)self->state < PLAYER_STATE_AIR && (pad->flags & PAD_BUTTON_TRIANGLE) && self->mine != 0) {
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

    if ((self->flags & (PAD_BUTTON_L2 | PAD_BUTTON_R2)) == 0) {
        return start;
    }
    step = (self->flags & PAD_BUTTON_L2) ? -1 : 1;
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
// the time is stamped. While it is on, guards keep their state (SettleAgentState) [inference: the
// Stun page freezing them]; UpdatePowerUps turns it off after 3 seconds.
void SetStunActive(Player* self, s32 active)
{
    void* agents[STUN_AGENT_LIMIT];
    if (active == self->stunActive) {
        return;
    }
    s32 count = GatherObjectsById(self->world, OBJECT_SEARCH_WORLD | OBJECT_SEARCH_UNATTACHED, CLASS_AGENT, 0, STUN_AGENT_LIMIT, agents);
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

// Slot 16 of the counted collider: starts the placed object, resolves its link and takes it out of
// its parent's list (slot 3).
void StartCountedCollider(CountedCollider* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 1, (ObjectLink*)g_countedColliderLinkIds);
    self->desc->removeFromParent(self);
}

// Counts a touch: unless forced it sends message 0x17 and counts one off, returning while touches
// are left; otherwise it notifies its target, plays sound 0x67, raises script event 2 and takes the
// object out of its parent's list (slot 3).
void TakeCountedColliderTouch(CountedCollider* self, void* toucher, s32 forced)
{
    if (forced == 0) {
        HitNotice notice;
        notice.source = toucher;
        notice.receiver = self;
        self->desc->sendNotification(self, COUNTED_NOTIFY_HIT_NOTICE, &notice);
        self->touchesLeft = self->touchesLeft - 1;
        if (self->touchesLeft > 0) {
            return;
        }
    }
    SendEmptyMessage((MemberObject*)self->target);
    StartSoundEffect(COUNTED_SOUND_SPENT, 0, 0, &self->worldPos, 4000.0f, 750.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    TriggerScriptEvent(self, COUNTED_SCRIPT_EVENT_SPENT, 0, 0);
    self->desc->removeFromParent(self);
}

// Per-frame update of a counted collider: updates it as a collider, then counts a touch by the
// player when the player is more than 2000 units away, or by the first object in its contacts when
// it has no parent, and frees the contact chain.
void UpdateCountedCollider(CountedCollider* self, f32 dt)
{
    UpdateCollider(self, dt);
    if (g_player != 0 && COUNTED_RELEASE_DISTANCE < Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(g_player->worldPos))))) {
        TakeCountedColliderTouch(self, g_player, 1);
    } else if (self->parent == 0) {
        BodyContact* contact = (BodyContact*)self->contacts;
        if (contact != 0) {
            // The contact's other end
            s32 other = self->root == contact->end[0].body;
            TakeCountedColliderTouch(self, contact->end[other].part, 0);
        }
    }
    FreePooledContactChain(self->world, self->contacts);
    self->contacts = 0;
}

// Slot 28 of the counted collider: steps the collider and, without a parent, steers it toward its
// upright rotation.
void StepCountedCollider(CountedCollider* self, f32 dt)
{
    u8 upright[0x30];

    StepCollider(self, dt);
    if (self->parent == 0) {
        RotateMatrixUpright(&self->rot, 0, (Mat3*)upright);
        SteerColliderTowardRotation(self, (Mat3*)upright, (f32*)self->rotationSpring, (Vec4*)&g_zeroVector, (f32*)self->spinSpring, dt);
    }
}

// Slot 63 (collectContacts) of the counted collider: sorts its body's contacts by the other part's
// mode into its contact chain (ExtractContactsByPartMode).
void CollectCountedColliderContacts(CountedCollider* self)
{
    ExtractContactsByPartMode(self, (BodyContact**)&self->contacts);
}

// Slot 45 of the counted collider: handles the object event and, when it does damage
// (OBJECT_EVENT_FLAG_DAMAGE), takes a touch from its source (forced when the source's root is the
// player) and frees its contact chain.
s32 HandleCountedColliderEvent(CountedCollider* self, ObjectEvent* ev)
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
        TakeCountedColliderTouch(self, ev->source, root == g_player);
        FreePooledContactChain(self->world, self->contacts);
        self->contacts = 0;
    }
    return handled;
}

struct FrameDescHolder;
struct FrameSourceDesc { u8 pad00[0x1C]; void (*getFrame)(FrameDescHolder* self, Mat3* out); };
struct FrameDescHolder { FrameSourceDesc* desc; };

// Slot 19 of the counted collider: with a matrix attachment, rotates the attached frame by its own
// and transforms its mesh into world space; without one, the plain collider frame.
void ComputeCountedColliderWorldFrame(CountedCollider* self)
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
        // Retail also stores the rows into two more matrices it never reads (dropping them, tried,
        // changes the frame and the stores).
        Vu0::Q(copyB.r[0]) = row0;
        Vu0::Q(copyA.r[0]) = row0;
        Vu0::Q(copyB.r[1]) = row1;
        Vu0::Q(copyA.r[1]) = row1;
        Vu0::Q(copyB.r[2]) = row2;
        Vu0::Q(copyA.r[2]) = row2;
        Vu0::Q(world.r[0]) = row0;
        Vu0::Q(world.r[1]) = row1;
        Vu0::Q(world.r[2]) = row2;
        TransformMeshToWorld(&self->mesh, &self->meshCopy, *(Qword128*)&self->worldPos, &world);
    } else {
        ComputeColliderWorldFrame(self);
    }
}

// Slot 13 of the counted collider: placed object handling, and on kind 10 it records a contact with
// the message's object in its contact chain.
void HandleCountedColliderNotification(CountedCollider* self, s32 kind, ObjectMessage* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == COUNTED_NOTIFY_TOUCHED) {
        CreatePooledContact(self, (void*)msg->kind, &self->worldPos, (void*)&g_unitZVector, 0.0f, 10, 0, 0, &self->contacts);
    }
}
