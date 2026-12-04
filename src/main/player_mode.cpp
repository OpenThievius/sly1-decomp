// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "power_up.h"
#include "vu0.h"
#include "asm_func.h"
#include "counted_collider.h"
#include "switched_collider.h"
#include "globals.h"
#include "game_progress.h"
#include "pad_record.h"
#include "object_message.h"
#include "screen_element.h"
#include "game_clock.h"
#include "vu0.h"
#include "object_finder.h"
#include "pickup.h"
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
struct MemberObject;
struct PlacedObject;
struct World;

struct Mat3;


// Types other files define, named by the parameters of their functions declared here.
struct ObjectLink;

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

struct ContactObject;

struct ContactEvent {
    ContactObject* ref;
    u8 pad0[0xC - 4];
    s32 flags;
};



struct ObjectEvent;
s32 HandleObjectEvent(Collider* self, ObjectEvent* shape);

void ExtractContactsByPartMode(Collider* self, BodyContact** out);


struct CountedTouchMessage {
    void* self;
    void* v;
};

struct PlayingSound;
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* p2, Vec4* p3,
                   f32 fa, f32 fb, f32 fc, f32 fd, f32 fe, f32* p4, U64P* p5);

// An object of id 0x105, as SetStunActive reads it: the animation it seeks.
struct StunEffectObject { u8 pad[0x7E0]; void* obj; };




void StepCollider(Collider* self, f32 t);
void SteerColliderTowardRotation(Collider* self, Mat3* target, f32* pull, Vec4* aim, f32* turn, f32 limit);


struct PooledContact;


struct PlayerHeldObject;
extern f32 g_stepScale;

void TakeCountedColliderTouch(CountedCollider* self, void* v, s32 flag);
void SetStunActive(Player* self, s32 active);

void SelectPowerUp(s32 powerUp);
s32 FindNextUsablePowerUp(PadRecord* self, s32 start, s32 count, s32* table);
void TakeCountedColliderTouch(CountedCollider* self, void* v, s32 flag);
s32 HandleCountedColliderEvent(CountedCollider* a0, ContactEvent* a1);
void HandleCountedColliderNotification(CountedCollider* self, s32 kind, ObjectMessage* msg);

// Selects a power-up (POWER_UP_NONE for none) and shows its label under Triangle. First it ends what
// the old one was doing: a roll stops, a thrown hat fades out, a touched object is let go, the game's
// speed and the stun go back to normal. The selection is stored only while the player is the
// active collider. The label is shown unless it was the last shown (GameProgress::lastPowerUp, kept
// in the save so the selection comes back after a load).
void SelectPowerUp(s32 powerUp)
{
    switch (g_selectedPowerUp) {
    case POWER_UP_ROLL:
        if (g_player == 0)
            goto tail;
        if (g_player->state == PLAYER_STATE_ROLL)
            SetPlayerState(g_player, PLAYER_STATE_STAND, PLAYER_SUBSTATE_NONE);
        break;
    case POWER_UP_MINE:
        if (g_player == 0)
            goto tail;
        if (((PlayerHeldObject*)g_player->f1518) != 0) {
            if (IsObjectAttached((BaseObject*)g_player->f1518) != 0)
                FadeOutPlacedObject((Collider*)((g_player->f1518)), 0.5f);
        }
        break;
    }
    if (g_player != 0) {
        g_stepScale = 1.0f;
        if (((PlayerHeldObject*)g_player->contactOwner) != 0) {
            if (IsObjectAttached((BaseObject*)g_player->contactOwner) != 0)
                TakeCountedColliderTouch((CountedCollider*)g_player->contactOwner, g_player, 1);
        }
        SetStunActive(g_player, 0);
        if (g_player != 0) {
            if ((void*)g_player == GetActiveSwitchedCollider())
                g_selectedPowerUp = powerUp;
        }
    }
tail:
    if (powerUp != g_saveData->lastPowerUp && (u32)powerUp < POWER_UP_COUNT) {
        SetScreenElementHoldTime(&g_buttonHintElement, (g_player != 0 && (void*)g_player == GetActiveSwitchedCollider()) ? 3.0f : 8.0f);
        SetScreenElementScale(&g_buttonHintElement, 0.6f);
        g_buttonHintElement.vt->setText(&g_buttonHintElement, g_powerUpLabels[powerUp]);
        g_buttonHintElement.vt->show(&g_buttonHintElement);
        g_saveData->lastPowerUp = powerUp;
    }
}

extern f32 g_frameStep;
extern s32 g_padSelectFlags;
void SelectPowerUp(s32 powerUp);
struct RampProfile;
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// The power-ups each frame: drops the selection when the world no longer allows it, lets L2 and R2
// step to the next usable one unless the current one is busy (a roll, a dive, a decoy, the stun
// or the hat still at work, the player dying, a text box open), and runs the selected one on
// Triangle: Fast eases the game's speed up while held, Slow slows it, and Roll, Decoy, Stun and
// Mine put the player in their states.
void UpdatePowerUps(Player* self, PadRecord* pad)
{
    s32 ok;
    if (g_selectedPowerUp >= 0) {
        if ((g_powerUpRewards[g_selectedPowerUp] & GetUsableVaultRewards()) == 0) {
            SelectPowerUp(-1);
            g_saveData->lastPowerUp = -1;
        }
    }
    switch (g_selectedPowerUp) {
    case POWER_UP_NONE:
        ok = 1;
        break;
    case POWER_UP_SLOW:
    case POWER_UP_FAST:
        ok = AreFloatsNearlyEqual(g_stepScale, 1.0f, 0.0001f);
        break;
    case POWER_UP_ROLL:
        ok = 0;
        if (g_player == 0 || g_player->state != PLAYER_STATE_ROLL) {
            ok = 1;
        }
        break;
    case POWER_UP_DIVE:
        ok = 0;
        if (g_player == 0) {
            ok = 1;
            break;
        }
        {
            s32 state = g_player->state;
            if (state == 10) {
                break;
            }
            if (state == 2 && g_player->subState == PLAYER_SUBSTATE_DIVE_COLLECTION) {
                break;
            }
        }
        ok = 1;
        break;
    case POWER_UP_DECOY:
        ok = g_player->state != PLAYER_STATE_DECOY;
        break;
    case POWER_UP_STUN:
        ok = 0;
        if (g_player->state != PLAYER_STATE_STUN) {
            ok = g_player->stunActive == 0;
        }
        break;
    case POWER_UP_MINE:
        ok = g_player->state != PLAYER_STATE_MINE;
        break;
    }
    if (g_player != 0 && g_player->state == PLAYER_STATE_HURT) {
        ok = 0;
    }
    if (g_typedTextCaptionBox.mode != 0) {
        ok = 0;
    }
    if (ok && (pad->flags & (PAD_BUTTON_L2 | PAD_BUTTON_R2))) {
        s32 m = FindNextUsablePowerUp(pad, g_selectedPowerUp, POWER_UP_COUNT, g_powerUpRewards);
        g_saveData->lastPowerUp = -1;
        SelectPowerUp(m);
    }
    switch (g_selectedPowerUp) {
    case POWER_UP_FAST:
        if (g_typedTextCaptionBox.state == 3) {
            self->speedUpAmount = 0.0f;
        } else if (pad->buttons & PAD_BUTTON_TRIANGLE) {
            self->speedUpAmount = 1.0f;
        } else {
            self->speedUpAmount = ApproachValueWithRamp(self->speedUpAmount, 0.0f, g_frameStep, (RampProfile*)g_fastTimeRamp, 0);
        }
        g_stepScale = self->speedUpAmount * g_fastTimeScale + (1.0f - self->speedUpAmount);
        break;
    case POWER_UP_SLOW:
        if (g_padSelectFlags & 3) {
            self->slowDownHeld = 0;
        } else if (g_typedTextCaptionBox.state == 3) {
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
        if ((u32)self->state < PLAYER_STATE_AIR && (pad->flags & PAD_BUTTON_TRIANGLE) && self->contactOwner != 0) {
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
        if (self->stunActive != 0 && 3.0f < g_gameClock.time - self->stunTime) {
            SetStunActive(self, 0);
        }
        break;
    case POWER_UP_MINE:
        if ((u32)self->state < PLAYER_STATE_AIR && (pad->flags & PAD_BUTTON_TRIANGLE) && self->f1518 != 0) {
            ClearPadPressedBits(pad, PAD_BUTTON_TRIANGLE);
            if (IsObjectAttached((BaseObject*)self->f1518)) {
                Vec4 d;
                Vu0::Q(d) = Vu0::Sub(Vu0::Q(((PlacedObject*)self->f1518)->v140), Vu0::Q(self->v140));
                self->heading = ArctangentOfRatio(d.y, d.x);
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

// Turns the stun on (active nonzero) or off, once per change: plays the animation of every object
// of id 0x105 (kind 8) in the world from its start, or sets it to its end, and stamps the time. While
// it is on, guards keep their state (SettleAgentState) [inference: the Stun page freezing them];
// UpdatePowerUps turns it off after 3 seconds.
void SetStunActive(Player* self, s32 active)
{
    void* buf[0x100];
    if (active == self->stunActive) {
        return;
    }
    s32 n = GatherObjectsById(self->world, 0x105, 8, 0, 0x100, buf);
    for (s32 i = 0; i < n; i++) {
        StunEffectObject* item = (StunEffectObject*)buf[i];
        if (item->obj != 0) {
            SeekAnimationPlayer((AnimationPlayer*)item->obj, 1, 0.0f, active != 0 ? 0.0f : 1.0f);
        }
    }
    self->stunActive = active;
    self->stunTime = g_gameClock.time;
}

// Slot 16 of the counted collider: starts the placed object, resolves its link and calls its slot
// 3.
void StartCountedCollider(CountedCollider* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 1, (ObjectLink*)g_countedColliderLinkIds);
    self->desc->m03(self);
}

// Counts a touch: unless forced (flag set) it sends message 0x17 and counts one off, returning
// while touches are left; otherwise it notifies its target, plays sound 0x67, raises script event 2
// and calls its slot 3.
void TakeCountedColliderTouch(CountedCollider* self, void* v, s32 flag)
{
    if (flag == 0) {
        CountedTouchMessage msg;
        msg.v = v;
        msg.self = self;
        self->desc->m0E(self, 0x17, &msg);
        self->touchesLeft = self->touchesLeft - 1;
        if (self->touchesLeft > 0) {
            return;
        }
    }
    SendEmptyMessage((MemberObject*)self->target);
    StartSoundEffect(0x67, 0, 0, &self->v140, 4000.0f, 750.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    TriggerScriptEvent(self, 2, 0, 0);
    self->desc->m03(self);
}

void UpdateCollider(Collider* self, f32 dt);

// Per-frame update of a counted collider: updates it as a collider, then counts a touch by the
// player when the player is more than 2000 units away, or by the first object in its contacts when
// it has no parent, and frees the contact chain.
void UpdateCountedCollider(CountedCollider* self, f32 dt)
{
    UpdateCollider(self, dt);
    if (g_player != 0 && 2000.0f < Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Q(self->v140), Vu0::Q(g_player->v140))))) {
        TakeCountedColliderTouch(self, g_player, 1);
    } else if (self->parent == 0) {
        BodyContact* c = (BodyContact*)self->contacts;
        if (c != 0) {
            s32 i = self->root == c->end[0].body;
            TakeCountedColliderTouch(self, c->end[i].part, 0);
        }
    }
    FreePooledContactChain(self->world, self->contacts);
    self->contacts = 0;
}

// Slot 28 of the counted collider: steps the collider and, without a parent, steers it toward its
// upright rotation.
void StepCountedCollider(CountedCollider* self, f32 t)
{
    u8 buf[0x30];

    StepCollider(self, t);
    if (self->parent == 0) {
        RotateMatrixUpright(&self->rot, 0, (Mat3*)buf);
        SteerColliderTowardRotation(self, (Mat3*)buf, (f32*)self->p214, (Vec4*)&g_zeroVector, (f32*)self->p218, t);
    }
}

void CollectCountedColliderContacts(CountedCollider* self)
{
    ExtractContactsByPartMode(self, (BodyContact**)&self->contacts);
}

// Slot 45 of the counted collider: handles the object event and, for a contact (flag 0x20), takes a
// touch from the other object (forced when that is the player) and frees its contact chain.
s32 HandleCountedColliderEvent(CountedCollider* a0, ContactEvent* a1)
{
    s32 r = HandleObjectEvent(a0, (ObjectEvent*)a1);
    if (r != 0 && (a1->flags & 0x20)) {
        ContactObject* a2 = a1->ref;
        s32 v1;
        if (a2->vtbl[2] & 1) {
            v1 = a2->root;
        } else {
            v1 = a2->parent->root;
        }
        TakeCountedColliderTouch(a0, a1->ref, (v1 ^ (s32)g_player) == 0);
        FreePooledContactChain(a0->world, a0->contacts);
        a0->contacts = 0;
    }
    return r;
}

struct FrameDescHolder;
struct FrameSourceDesc { u8 pad00[0x1C]; void (*getFrame)(FrameDescHolder* self, Mat3* out); };
struct FrameDescHolder { FrameSourceDesc* desc; };
typedef u64 Qword128 __attribute__((mode(TI)));
void ComputeColliderWorldFrame(Collider* self);
void TransformMeshToWorld(CollisionMesh* a, CollisionMesh* b, Qword128 q, Mat3* c);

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
        u128 r0 = Vu0::RotateUntied(self->m110, Vu0::Q(frame.r[0]));
        u128 r1 = Vu0::RotateUntied(self->m110, Vu0::Q(frame.r[1]));
        u128 r2 = Vu0::RotateUntied(self->m110, Vu0::Q(frame.r[2]));
        Vu0::Q(copyB.r[0]) = r0;
        Vu0::Q(copyA.r[0]) = r0;
        Vu0::Q(copyB.r[1]) = r1;
        Vu0::Q(copyA.r[1]) = r1;
        Vu0::Q(copyB.r[2]) = r2;
        Vu0::Q(copyA.r[2]) = r2;
        Vu0::Q(world.r[0]) = r0;
        Vu0::Q(world.r[1]) = r1;
        Vu0::Q(world.r[2]) = r2;
        TransformMeshToWorld(&self->mesh, &self->meshCopy, *(Qword128*)&self->v140, &world);
    } else {
        ComputeColliderWorldFrame(self);
    }
}

// Slot 13 of the counted collider: placed object handling, and on kind 10 it records a contact with
// the message's object in its contact chain.
void HandleCountedColliderNotification(CountedCollider* self, s32 kind, ObjectMessage* msg)
{
    HandlePlacedObjectNotification(self, kind, msg);
    if (kind == 10) {
        CreatePooledContact(self, (void*)msg->kind, &self->v140, (void*)&g_unitZVector, 0.0f, 10, 0, 0, &self->contacts);
    }
}
