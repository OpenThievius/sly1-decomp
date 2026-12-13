// SPDX-License-Identifier: CC0-1.0
// 0x1A98F8 to 0x1A9C68: the Panda King (class 0x0D, an agent; the boss of episode 4): his start,
// sight test, goal and state updates, his health gauge (g_gaugeBarElement, as muggshot_boss.cpp
// and clockwerk_boss.cpp show their bosses'), his hits and his defeat. It has no .rodata and no
// .data.
// Choice: cut by role out of object_pool.cpp on 2026-12-10 (object_pool.cpp says why no signal
// shows the cuts). Both its ends could be any function start from 0x1A80E0 to 0x1A9C68; they are
// where his methods begin and end.
// Its name is ours, after the boss.
#include "common.h"
#include "player_state.h"
#include "agent_state.h"
#include "attachment.h"

#include "globals.h"
#include "memory_card.h"
#include "functions/agent.h"
#include "functions/game_progress.h"
#include "functions/memory_card.h"
#include "functions/placed_object.h"
#include "functions/screen_element.h"
#include "vu0.h"
#include "functions/element_stack.h"
#include "functions/world.h"
#include "object_event.h"
#include "object_message.h"

#define PANDA_KING_MESSAGE_HIT 6            // SlotMessage::kind of the hit message (where, which way) [inference]

// The Panda King's start method (the boss of episode 4): starts the agent and makes himself the
// world's active follower.
void StartPandaKingBoss(PandaKingBoss* self)
{
    StartAgent(self);
    SetWorldActiveFollower(self->world, self);
}

// The Panda King's sight test (AgentDescriptor slot at 0x16C): never while the pad-select hold is
// set, else whatever his script last set (seesTarget).
s32 CanPandaKingBossSeeTarget(PandaKingBoss* self)
{
    if (IsPadSelectFlagHeld(self->world) != 0)
        return 0;
    return self->seesTarget;
}

// The Panda King's goal update: the agent's goal and, while hurt (state 16), the position of the
// target his selectTarget method picks, so that he faces it
// (UpdatePandaKingBossState).
void UpdatePandaKingBossGoal(PandaKingBoss* self, s32 onEntry)
{
    UpdateAgentGoal(self, onEntry);
    if (self->state == AGENT_STATE_HURT) {
        void* target = self->desc08()->selectTarget(self);
        if (target != NULL)
            SetAgentGoalPoint(self, &((PlacedObject*)target)->worldPos);
    }
}

// The Panda King's state update: the agent's state update and, while hurt (state 16), turning
// toward the goal point.
void UpdatePandaKingBossState(PandaKingBoss* self)
{
    UpdateAgentState(self);
    if (self->state == AGENT_STATE_HURT)
        FaceAgentTowardGoalPoint(self);
}

// The Panda King's enter-state method: enters the agent state; on his defeat it marks the boss of
// episode 4 beaten (MarkBossBeaten(4)) and saves the game.
void EnterPandaKingBossState(PandaKingBoss* self, s32 evt, Animation* anim)
{
    EnterAgentState(self, evt, anim);
    if (self->state == AGENT_STATE_DEFEATED) {
        MarkBossBeaten(4);
        StartMemoryCardSave(&g_memoryCard);
    }
}

// The Panda King's update method: updates the agent, then stops and forgets the player of his hit
// animation once its rate has fallen to 0.
void UpdatePandaKingBoss(PandaKingBoss* self, f32 dt)
{
    UpdateAgent(self, dt);
    if (self->hitPlayer != NULL && self->hitPlayer->speed == 0.0f) {
        StopAnimationPlayer(self->hitPlayer);
        self->hitPlayer = NULL;
    }
}

// The Panda King's screen-element method: shows his health gauge (g_gaugeBarElement) while no menu
// or fade is up, otherwise hides it.
void ShowPandaKingBossBar(void)
{
    if (AreMenusAndFadeClear()) {
        g_gaugeBarElement.vt->show(&g_gaugeBarElement);
    } else {
        g_gaugeBarElement.vt->hide(&g_gaugeBarElement);
    }
}

// The Panda King's object event handler: on a damaging event (once his hit animations are set) he
// counts the hit, lowers his gauge, sends the hit message (where and which way) to his member
// group and plays one of three hit animations, chosen by the attack (the cane's, by Sly's cane
// mode, or the jump attack's), and takes the damage flag off the event; then he handles it as
// any agent. With the flag gone, the agent's handler (HandleAgentObjectEvent) sees no damage, so
// such a hit changes neither his state nor his hits left: only a hit taken while he has no hit
// animations makes him hurt (AGENT_STATE_HURT) or, with no hits left, defeated.
s32 HandlePandaKingBossObjectEvent(PandaKingBoss* self, ObjectEvent* ev)
{
    if (self->hitAnimation != NULL && (ev->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) != 0) {
        self->hitCount++;
        DecrementGaugeCount(&g_gaugeBarElement);
        if (self->memberGroup != NULL) {
            SlotMessage msg;
            msg.kind = PANDA_KING_MESSAGE_HIT;
            msg.vb = ev->pos;
            Vu0::Set(msg.va, Vu0::NormalizeOrMoved(Vu0::Q(ev->velocity), Vu0::Q(g_unitXVector)));
            self->memberGroup->desc->receiveMessage(self->memberGroup, &msg);
        }
        // The reaction: by the cane's attack mode, the jump attack's, or the default
        Animation* hitAnimation;
        if ((ev->attackMask & ATTACK_KIND_CANE) != 0) {
            if (g_player == NULL || g_player->caneMode == PLAYER_CANE_MODE_ATTACK_A || g_player->caneMode == PLAYER_CANE_MODE_ATTACK_A_STANDING)
                hitAnimation = self->hitAnimation;
            else
                hitAnimation = self->altHitAnimation;
        } else if ((ev->attackMask & ATTACK_KIND_JUMP_ATTACK) != 0) {
            hitAnimation = self->thirdHitAnimation;
        } else {
            hitAnimation = self->hitAnimation;
        }
        ReplaceAnimationPlayer(hitAnimation, self, 1, &self->hitPlayer, 0.0f, 1.0f);
        ev->eventFlags &= ~OBJECT_EVENT_FLAG_DAMAGE;
    }
    return HandleAgentObjectEvent(self, ev);
}

// Sets the Panda King's three hit animations (a script host function).
void SetPandaKingBossValues(PandaKingBoss* self, Animation* hit, Animation* altHit, Animation* thirdHit)
{
    self->hitAnimation = hit;
    self->altHitAnimation = altHit;
    self->thirdHitAnimation = thirdHit;
}
