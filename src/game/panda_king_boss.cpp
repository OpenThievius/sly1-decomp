// SPDX-License-Identifier: CC0-1.0
// The Panda King, the boss of Fire in the Sky (PandaKingBoss, an agent). The level's script runs his
// attacks; here he takes Sly's blows. Ten of them make a bout: they shake him and empty his power
// meter, then the script takes his hit animations away, and the next blow hurts him.
#include "common.h"
#include "player_state.h"
#include "agent_state.h"
#include "pose_source.h"
#include "attack_kind.h"
#include "effect_spawner.h"
#include "object_event.h"
#include "object_message.h"
#include "panda_king_boss.h"
#include "player.h"
#include "triggered_effect.h"
#include "vu0.h"
#include "functions/agent.h"
#include "functions/element_stack.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/memory_card.h"
#include "functions/panda_king_boss.h"
#include "functions/animation.h"
#include "functions/player.h"
#include "functions/screen_element.h"
#include "functions/screen_element_set.h"
#include "functions/world_builtins.h"

void StartPandaKingBoss(PandaKingBoss* self)
{
    StartAgent(self);
    SetWorldHudOwner(self->world, self);
}

s32 CanPandaKingBossSeeTarget(PandaKingBoss* self)
{
    if (IsPadSelectFlagHeld(self->world)) {
        return 0;
    }
    return self->seesTarget;
}

// Hurt, he turns to Sly.
void UpdatePandaKingBossGoal(PandaKingBoss* self, s32 onEntry)
{
    UpdateAgentGoal(self, onEntry);
    if (self->state == AGENT_STATE_HURT) {
        PlacedObject* target = self->descriptor()->selectTarget(self);
        if (target) {
            SetAgentGoalPoint(self, &target->worldPos);
        }
    }
}

void UpdatePandaKingBossState(PandaKingBoss* self)
{
    UpdateAgentState(self);
    if (self->state == AGENT_STATE_HURT) {
        FaceAgentTowardGoalPoint(self);
    }
}

void EnterPandaKingBossState(PandaKingBoss* self, s32 previousState, Animation* clip)
{
    EnterAgentState(self, previousState, clip);
    if (self->state == AGENT_STATE_DEFEATED) {
        MarkBossBeaten(EPISODE_FIRE_IN_THE_SKY);
        StartMemoryCardSave(&g_memoryCard);
    }
}

void UpdatePandaKingBoss(PandaKingBoss* self, f32 dt)
{
    UpdateAgent(self, dt);
    if (self->hitPlayer && self->hitPlayer->speed == 0.0f) {
        StopAnimationPlayer(self->hitPlayer);
        self->hitPlayer = NULL;
    }
}

void ShowPandaKingBossGauge(PandaKingBoss* self)
{
    if (AreMenusAndFadeClear()) {
        g_bossGauge.vt->show(&g_bossGauge);
    } else {
        g_bossGauge.vt->hide(&g_bossGauge);
    }
}

// While he has his hit animations a blow only counts and shakes him, the way it falls. Without them it
// hurts or defeats him as it does any agent.
s32 HandlePandaKingBossObjectEvent(PandaKingBoss* self, ObjectEvent* event)
{
    if (self->hitAnimation && (event->eventFlags & OBJECT_EVENT_FLAG_DAMAGE) != 0) {
        self->hitCount++;
        DecrementBossGauge(&g_bossGauge);
        if (self->hitEffect) {
            ObjectMessage message;
            message.flags = SPAWN_MESSAGE_DIRECTION | SPAWN_MESSAGE_POINT;
            message.point = event->pos;
            Vu0::Set(message.direction, Vu0::NormalizeOr(Vu0::Q(event->velocity), Vu0::Q(g_unitXVector)));
            self->hitEffect->desc->receiveMessage(self->hitEffect, &message);
        }
        Animation* hitAnimation;
        if ((event->attackMask & ATTACK_KIND_CANE) != 0) {
            if (!g_player || g_player->caneMode == PLAYER_CANE_MODE_FOREHAND
                || g_player->caneMode == PLAYER_CANE_MODE_FOREHAND_STANDING) {
                hitAnimation = self->hitAnimation;
            } else {
                hitAnimation = self->backhandHitAnimation;
            }
        } else if ((event->attackMask & ATTACK_KIND_JUMP_ATTACK) != 0) {
            hitAnimation = self->jumpAttackHitAnimation;
        } else {
            hitAnimation = self->hitAnimation;
        }
        ReplaceAnimationPlayer(hitAnimation, self, ANIMATION_PLAYER_FOLLOW_CURVES, &self->hitPlayer, 0.0f, 1.0f);
        event->eventFlags &= ~OBJECT_EVENT_FLAG_DAMAGE;
    }
    return HandleAgentObjectEvent(self, event);
}

void SetPandaKingBossHitAnimations(PandaKingBoss* self, Animation* hit, Animation* otherSwing, Animation* jumpAttack)
{
    self->hitAnimation = hit;
    self->backhandHitAnimation = otherSwing;
    self->jumpAttackHitAnimation = jumpAttack;
}
