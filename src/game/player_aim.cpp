// SPDX-License-Identifier: CC0-1.0
// The player's cane: what it does (PlayerCaneMode), the combo of attacks on Square, and the turn to what an attack may
// hit.
#include "common.h"
#include "animation.h"
#include "placed_object.h"
#include "attack_kind.h"
#include "player_state.h"
#include "player.h"
#include "pad_record.h"
#include "pose_source.h"
#include "list_iter.h"
#include "vu0.h"
#include "aim_spot.h"
#include "heading_direction.h"
#include "path_curve_object.h"
#include "aim_blend_grid.h"
#include "class_id.h"
#include "player_control.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/collider_contact.h"
#include "functions/matrix.h"
#include "functions/aim_blend_grid.h"
#include "functions/transform_object.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "functions/player.h"
#include "functions/player_aim.h"
#include "functions/state_walker.h"
#include "functions/character.h"
#include "functions/math_helpers.h"
#include "functions/sound_system.h"
#include "functions/aim_spot.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "libm.h"
#include "scalar_math.h"
#include "sound_effect.h"
#include "sound_effect_id.h"

// Each cane mode's counterpart in the other stance, moving or standing.
struct CaneModeCounterparts {
    s32 mode[PLAYER_CANE_MODE_COUNT]; // by PlayerCaneMode
    f32 unusedDuration;
};

// Whether the next swing is a backhand: the middle of the cane, in his frame, is on his left. The two globals force a
// side.
#define IS_BACKHAND_NEXT(middle) (g_forceForehand == 0 && (g_forceBackhand != 0 || !((middle).y < 0.0f)))

#define CANE_REACH_DURATION 0.1f
#define SQUARE_PRESS_WINDOW 0.35f   // how long ago a Square press still starts an attack
// From where the attack strikes; a spot on a controllable counts as 250 nearer (g_characterAimBias).
#define AIM_SPOT_MAX_DISTANCE 300.0f
// A cane attack's aim: the turn limit (half a turn standing, about a quarter moving), how far ahead
// it looks, and the height band (from -50 over 110 units) that blends a low swing into a high one.
#define CANE_AIM_TURN_LIMIT_MOVING 1.6f
#define CANE_AIM_TURN_LIMIT_STANDING 3.15f
#define CANE_AIM_LEAD_TIME 0.15f
#define CANE_AIM_LOW_HEIGHT -50.0f
#define CANE_AIM_HEIGHT_SCALE 0.009090909f // 1 / 110
// The aim of a dive and of a jump attack, which may turn him all the way round.
#define DIVE_AIM_LEAD_TIME 0.25f
#define DIVE_AIM_TURN_LIMIT 1.0f
#define JUMP_ATTACK_AIM_LEAD_TIME 0.25f
#define JUMP_ATTACK_AIM_TURN_LIMIT 3.15f

f32 g_attackPoseDelay = 0.06666667f;
f32 g_forehandDuration = 0.16666667f;
f32 g_backhandDuration = 0.116666675f;
CaneModeCounterparts g_caneModeStanceCounterpart = { {
    PLAYER_CANE_MODE_NONE, PLAYER_CANE_MODE_NONE, PLAYER_CANE_MODE_NONE, PLAYER_CANE_MODE_NONE,
    PLAYER_CANE_MODE_FOREHAND_STANDING, PLAYER_CANE_MODE_BACKHAND_STANDING, PLAYER_CANE_MODE_FOREHAND, PLAYER_CANE_MODE_BACKHAND,
    PLAYER_CANE_MODE_NONE, PLAYER_CANE_MODE_NONE, PLAYER_CANE_MODE_NONE, PLAYER_CANE_MODE_NONE,
}, 0.15f };
f32 g_characterAimBias = -250.0f;
f32 g_aimBlendOverride = -1.0f;
Vec4 g_caneAttackAimOffset = { 175.0f, 0.0f, 0.0f, 0.0f };
Vec4 g_diveAimOffset = { 250.0f, 0.0f, 125.0f, 0.0f };
Vec4 g_jumpAttackAimOffset = { 125.0f, 0.0f, 0.0f, 0.0f };
s32 g_forceForehand = 0;
s32 g_forceBackhand = 0;

// Ends the cane's mode: lets go of what it held, with its sound, and has him just stand after a standing attack.
static inline void LeavePlayerCaneMode(Player* self)
{
    s32 releaseSound;
    switch (self->caneMode) {
    case PLAYER_CANE_MODE_HOOK:
        releaseSound = self->swingHook->releaseSound;
        goto playReleaseSound;
    case PLAYER_CANE_MODE_CLIMB:
        releaseSound = self->climbable->releaseSound;
    playReleaseSound:
        PlaySoundEffect(releaseSound);
        // fall through
    case PLAYER_CANE_MODE_REACH:
        self->stateBits = 0;
        break;
    case PLAYER_CANE_MODE_FOREHAND_STANDING:
    case PLAYER_CANE_MODE_BACKHAND_STANDING:
    case PLAYER_CANE_MODE_FOREHAND_RECOIL:
    case PLAYER_CANE_MODE_BACKHAND_RECOIL:
        if (self->state == PLAYER_STATE_STAND) {
            TeleportStateWalker(self->stateWalker, PLAYER_KEY_STAND);
        }
        break;
    case PLAYER_CANE_MODE_NONE:
        break;
    }
}

// Has the parts that ease toward an animation's pose reach it in delay seconds.
static inline void ReachAnimationPoseWithin(AnimationPlayer* player, f32 delay)
{
    for (TrackPoseSource* follower = (TrackPoseSource*)player->followers.head; follower;
         follower = follower->playerLink.next) {
        if (follower->positionMode == POSE_SOURCE_MODE_RAMP) {
            follower->positionMode = POSE_SOURCE_MODE_RAMP_BY_END;
            follower->endTime = g_gameClock.time + delay;
        }
        if (follower->rotationMode == POSE_SOURCE_MODE_RAMP) {
            follower->rotationMode = POSE_SOURCE_MODE_RAMP_BY_END;
            follower->endTime = g_gameClock.time + delay;
        }
    }
}

// Starts a swing (a CaneSwingKind), which has hit nothing yet, aimed at the nearest thing to hit.
// Returns the blend of its clips.
static inline Animation* StartCaneSwing(Player* self, s32 swing)
{
    self->attackedObjectCount = 0;
    AimPlayerCaneAttackAhead(self, self->caneSwings[swing].clips, self->caneSwings[swing].blend);
    return self->caneSwings[swing].blend;
}

// Puts his state graph in the standing attack's state, if it has one.
static inline void PlayStandingAttackState(Player* self)
{
    if (FindGraphStateIndex(self->stateGraph, PLAYER_KEY_STANDING_ATTACK) >= 0) {
        TeleportStateWalker(self->stateWalker, PLAYER_KEY_STANDING_ATTACK);
    }
}

// The cane on his back takes the place of the one in his hand while he climbs.
static inline void SwapClimbCane(Player* self, s32 mode)
{
    s32 wasClimbing = self->caneMode == PLAYER_CANE_MODE_CLIMB_RELEASE || self->caneMode == PLAYER_CANE_MODE_CLIMB;
    s32 isClimbing = mode == PLAYER_CANE_MODE_CLIMB_RELEASE || mode == PLAYER_CANE_MODE_CLIMB;
    if (wasClimbing != isClimbing) {
        if (mode == PLAYER_CANE_MODE_CLIMB_RELEASE || mode == PLAYER_CANE_MODE_CLIMB) {
            self->climbCane->desc->addToParent(self->climbCane);
            self->climbCane->descriptor()->copyFrameFrom(self->climbCane, self->cane);
            self->cane->desc->removeFromParent(self->cane);
        } else {
            self->cane->desc->addToParent(self->cane);
            self->cane->descriptor()->copyFrameFrom(self->cane, self->climbCane);
            self->climbCane->desc->removeFromParent(self->climbCane);
        }
    }
}

// Whether two modes are the same swing in his two stances, standing and moving.
static inline s32 IsStanceCounterpart(s32 old, s32 mode)
{
    return mode != PLAYER_CANE_MODE_NONE && old != PLAYER_CANE_MODE_NONE && mode == g_caneModeStanceCounterpart.mode[old];
}

// Changes what the player's cane does: lets go of what it held, and starts the new mode's clip and sound.
// An attack picks its side and stance and aims at the nearest thing to hit, turning to it when he stands. When only
// the stance changes, the new stance's clip goes on from the time the old one was at.
void SetPlayerCaneMode(Player* self, s32 mode)
{
    s32 old = self->caneMode;
    if (old == mode) {
        return;
    }
    // A change of stance in the middle of an attack keeps the hitbox and the clip's time.
    s32 stanceChanged = IsStanceCounterpart(old, mode);
    Collider* hitbox = self->attackVolumes[ATTACK_VOLUME_CANE];
    if (hitbox && !stanceChanged) {
        hitbox->desc->removeFromParent(hitbox);
    }
    self->pendingFlags &= ~PLAYER_PENDING_CANE_MODE;
    LeavePlayerCaneMode(self);
    // Enter the new mode.
    f32 start = 0.0f;
    Animation* anim = NULL;
    f32 speed = 1.0f;
    f32 delay = 0.0f;
    s32 sound = SOUND_EFFECT_NONE;
    switch (mode) {
    case PLAYER_CANE_MODE_NONE:
        self->aimTarget = NULL;
        self->swingHook = NULL;
        self->climbable = NULL;
        break;
    case PLAYER_CANE_MODE_HOOK:
        self->stateBits = 0;
        break;
    case PLAYER_CANE_MODE_CLIMB:
        self->stateBits = 0;
        break;
    case PLAYER_CANE_MODE_CLIMB_GRAB:
        self->stateBits = 0;
        anim = self->caneClimbGrabAnim;
        break;
    case PLAYER_CANE_MODE_CLIMB_RELEASE:
        self->stateBits = 0;
        anim = self->caneClimbReleaseAnim;
        break;
    case PLAYER_CANE_MODE_REACH: {
        BlendAnimation* reach = self->aimGrid->blendAnimation;
        sound = SOUND_EFFECT_CANE_REACH;
        speed = 0.0f;
        anim = reach;
        start = reach->sequences->ranges[AIM_GRID_RANGE_SECOND_PART].start;
        self->stateBits = 0;
        self->releasedHook = NULL;
        self->releasedClimbable = NULL;
        self->caneModeEndTime = g_gameClock.time + CANE_REACH_DURATION;
        break;
    }
    case PLAYER_CANE_MODE_ATTACK: {
        // The side the cane is on now, so that the swings of a combo go back and forth.
        Vec4 canePoint; // the tip in his frame, then the middle of the cane
        self->attackedObjectCount = 0;
        self->squarePressTime = -1.0f;
        TransformPointBetweenFrames(NULL, self, &self->caneTip->worldPos, &canePoint);
        Vu0::Q(canePoint) = Vu0::PointBetween(canePoint, self->rightHand->pos, 0.5f);
        // The swing chosen goes on in its own case.
        if (self->state == PLAYER_STATE_STAND) {
            if (IS_BACKHAND_NEXT(canePoint)) {
                mode = PLAYER_CANE_MODE_BACKHAND_STANDING;
                goto backhandStanding;
            }
            mode = PLAYER_CANE_MODE_FOREHAND_STANDING;
            goto forehandStanding;
        } else if (IS_BACKHAND_NEXT(canePoint)) {
            mode = PLAYER_CANE_MODE_BACKHAND;
            goto backhand;
        }
        mode = PLAYER_CANE_MODE_FOREHAND;
    }
    // fall through
    case PLAYER_CANE_MODE_FOREHAND:
        anim = StartCaneSwing(self, CANE_SWING_FOREHAND);
        sound = SOUND_EFFECT_CANE_SWING;
        delay = g_attackPoseDelay;
        self->caneModeEndTime = g_gameClock.time + g_forehandDuration;
        break;
    case PLAYER_CANE_MODE_BACKHAND:
    backhand:
        anim = StartCaneSwing(self, CANE_SWING_BACKHAND);
        sound = SOUND_EFFECT_CANE_SWING;
        delay = g_attackPoseDelay;
        self->caneModeEndTime = g_gameClock.time + g_backhandDuration;
        break;
    case PLAYER_CANE_MODE_FOREHAND_STANDING:
    forehandStanding:
        anim = StartCaneSwing(self, CANE_SWING_FOREHAND_STANDING);
        sound = SOUND_EFFECT_CANE_SWING;
        delay = g_attackPoseDelay;
        PlayStandingAttackState(self);
        self->caneModeEndTime = g_gameClock.time + g_forehandDuration;
        break;
    case PLAYER_CANE_MODE_BACKHAND_STANDING:
    backhandStanding:
        anim = StartCaneSwing(self, CANE_SWING_BACKHAND_STANDING);
        sound = SOUND_EFFECT_CANE_SWING;
        delay = g_attackPoseDelay;
        PlayStandingAttackState(self);
        self->caneModeEndTime = g_gameClock.time + g_backhandDuration;
        break;
    case PLAYER_CANE_MODE_FOREHAND_RECOIL:
        anim = self->forehandRecoilAnim;
        break;
    case PLAYER_CANE_MODE_BACKHAND_RECOIL:
        anim = self->backhandRecoilAnim;
        break;
    }
    // The clip goes on from where it was.
    if (stanceChanged) {
        f32 playing = self->caneAnimPlayer->speed;
        start = self->caneAnimPlayer->time;
        if (playing == 0.0f) {
            if (start == 0.0f) {
                speed = -1.0f;
            } else if (start == self->caneAnimPlayer->anim->length) {
                speed = 1.0f;
            }
        } else {
            speed = playing;
        }
        sound = SOUND_EFFECT_NONE;
        speed /= self->caneAnimPlayer->speedScale;
    } else {
        self->nextAttackAllowed = 0;
    }
    SwapClimbCane(self, mode);
    self->caneMode = mode;
    self->caneModeStartTime = g_gameClock.time;
    self->caneReachPointCount = 0;
    ReplaceAnimationPlayer(anim, self, ANIMATION_PLAYER_FOLLOW_CURVES, &self->caneAnimPlayer, start, speed);
    if (delay != 0.0f) {
        ReachAnimationPoseWithin(self->caneAnimPlayer, delay);
    }
    if (sound != SOUND_EFFECT_NONE) {
        PlaySoundEffectAt(sound, &self->worldPos);
    }
}

// Lets go of a target that has gone, and keeps a reaching cane pointed at its hook or climbable.
void UpdatePlayerAimTarget(Player* self)
{
    if (self->aimTarget && !IsObjectAttached(self->aimTarget)) {
        self->aimTarget = NULL;
        self->swingHook = NULL;
        if (self->caneMode == PLAYER_CANE_MODE_REACH) {
            SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
        }
    }
    if (self->caneMode != PLAYER_CANE_MODE_REACH) {
        return;
    }
    if (self->aimTarget) {
        PoseAimGridAtSpot(self, self->aimGrid, self->aimTarget);
    } else if (self->climbable) {
        PoseAimGridAtClimbable(self, self->aimGrid, self->climbable, &self->climbGrabPos);
    }
}

// The player's reaction to Square: lets go of a hook, or attacks with the cane. A press counts for
// SQUARE_PRESS_WINDOW, so that the next attack of a combo can be asked for early; it starts once the clip
// allows it.
void HandlePlayerSquareButton(Player* self, PadRecord* pad)
{
    s32 mayAttack = 1;
    s32 pressed = pad->pressed & PAD_BUTTON_SQUARE;
    switch (self->state) {
    case PLAYER_STATE_SWING:
        if (pressed) {
            mayAttack = 0;
            SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        }
        break;
    case PLAYER_STATE_CONTEXT:
        switch (self->contextMode) {
        case PLAYER_CONTEXT_MODE_RAIL:
        case PLAYER_CONTEXT_MODE_SPIRE:
            break;
        default:
            mayAttack = 0;
            break;
        }
        break;
    case PLAYER_STATE_AIR:
    case PLAYER_STATE_HURT:
    case PLAYER_STATE_CLIMB:
    case PLAYER_STATE_LEDGE_HANG:
    case PLAYER_STATE_KEY_SCENE:
    case PLAYER_STATE_DIVE:
    case PLAYER_STATE_SCRIPTED:
    case PLAYER_STATE_BINOCUCOM:
    case PLAYER_STATE_ROLL:
        mayAttack = 0;
        break;
    case PLAYER_STATE_STAND:
        if (self->caneSwings[CANE_SWING_FOREHAND_STANDING].blend && self->caneSwings[CANE_SWING_BACKHAND_STANDING].blend) {
            switch (self->caneMode) {
            case PLAYER_CANE_MODE_FOREHAND:
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_FOREHAND_STANDING);
                break;
            case PLAYER_CANE_MODE_BACKHAND:
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_BACKHAND_STANDING);
                break;
            }
        }
        break;
    }
    if (pressed) {
        self->squarePressTime = g_gameClock.time;
    }
    // A recent press starts an attack, or the next one of the combo.
    s32 caneMode = self->caneMode;
    switch (caneMode) {
    case PLAYER_CANE_MODE_NONE:
        if (mayAttack && g_gameClock.time - self->squarePressTime < SQUARE_PRESS_WINDOW) {
            caneMode = PLAYER_CANE_MODE_ATTACK;
        }
        break;
    case PLAYER_CANE_MODE_FOREHAND:
    case PLAYER_CANE_MODE_BACKHAND:
    case PLAYER_CANE_MODE_FOREHAND_STANDING:
    case PLAYER_CANE_MODE_BACKHAND_STANDING:
        if (mayAttack && self->nextAttackAllowed && g_gameClock.time - self->squarePressTime < SQUARE_PRESS_WINDOW) {
            caneMode = PLAYER_CANE_MODE_ATTACK;
        }
        break;
    }
    SetPlayerCaneMode(self, caneMode);
}

// Finds the aim spot of an attack kind nearest to where the attack will strike: offset in the player's
// frame, leadTime from now, as he and the spot move. Only spots within maxAngle of his heading count, and one of a
// character or another controllable is preferred. outDir takes the way to it from where he will be, if there is one.
void FindNearestAimSpotAhead(Player* self, s32 attackMask, Vec4* offset, AimSpot** outSpot, Vec4* outDir,
                             f32 leadTime, f32 maxAngle)
{
    ListFrame frame;
    Mat3 headingRot;
    Vec4 laterPos;
    Vec4 offsetNow;
    Vec4 offsetLater;
    Vec4 shift;
    Mat3 spotRot;
    Vec4 spotOrigin;
    Vec4 spotNow;
    Vec4 spotLater;
    Vec4 wayToBest;
    ObjectList* list = &g_aimSpotList.list;
    f32 bestDist = AIM_SPOT_MAX_DISTANCE;
    AimSpot* best = NULL;
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &headingRot);
    Vu0::Q(laterPos) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(leadTime));
    TransformPointBetweenFrames(self, NULL, offset, &offsetNow);
    Vu0::Q(offsetLater) = Vu0::Add(Vu0::Rotate(headingRot, Vu0::Q(*offset)), Vu0::Q(laterPos));
    Vu0::Q(shift) = Vu0::Sub(Vu0::Q(offsetLater), Vu0::Q(offsetNow));
    for (AimSpot* spot = (AimSpot*)list->head; spot; spot = (AimSpot*)spot->link.next) {
        f32 segmentParam;
        f32 distance;
        if ((spot->attackMask & attackMask) == 0) {
            continue;
        }
        ComputeObjectFrameAhead(spot->parent, NULL, leadTime, &spotOrigin, &spotRot, NULL, NULL);
        GetObjectWorldPosition(spot, &spotNow);
        Vu0::Q(spotNow) = Vu0::Add(Vu0::Q(spotNow), Vu0::Q(shift));
        Vu0::Q(spotLater) = Vu0::Add(Vu0::Rotate(spotRot, Vu0::Q(spot->pos)), Vu0::Q(spotOrigin));
        MeasurePointToSegment(&offsetLater, &spotNow, &spotLater, &segmentParam, &distance);
        if (spot->parent && (spot->parent->root->desc->flags & CLASS_FLAG_CONTROLLABLE)) {
            distance += g_characterAimBias;
        }
        if (distance < bestDist) {
            f32 turn = WrapAngle(GetHeadingBetween(self->worldPos, spotNow) - self->heading);
            if (fabsf(turn) > maxAngle) {
                continue;
            }
            best = spot;
            Vu0::Q(wayToBest) = Vu0::Sub(Vu0::Q(spotLater), Vu0::Q(laterPos));
            bestDist = distance;
        }
    }
    *outSpot = best;
    *outDir = wayToBest;
}

// Makes a spot, or none, what the player aims at, in place of a hook or a climbable.
static inline void TakeAimTarget(Player* self, AimSpot* spot)
{
    self->swingHook = NULL;
    self->aimTarget = spot;
    self->climbable = NULL;
}

// Turns the player along dir.
static inline void TurnPlayerAlong(Player* self, const Vec4& dir)
{
    self->heading = ArctangentOfRatio(dir.y, dir.x);
    TurnCharacterTowardHeading(self);
}

// Aims at a spot, or none, and turns the player along dir, the way to it.
static inline void TurnTowardAimSpot(Player* self, AimSpot* spot, const Vec4& dir)
{
    TakeAimTarget(self, spot);
    if (spot) {
        TurnPlayerAlong(self, dir);
    }
}

// Aims a cane attack at the nearest spot ahead: blends the low swing into the high one by its height, and
// turns the player to it when he stands. With nothing to hit, he swings high.
void AimPlayerCaneAttackAhead(Player* self, BlendItemSlot* clips, BlendAnimation* blend)
{
    AimSpot* spot;
    Vec4 dir;
    f32 turnLimit = self->state == PLAYER_STATE_STAND ? CANE_AIM_TURN_LIMIT_STANDING : CANE_AIM_TURN_LIMIT_MOVING;
    FindNearestAimSpotAhead(self, ATTACK_KIND_CANE, &g_caneAttackAimOffset, &spot, &dir,
                            CANE_AIM_LEAD_TIME, turnLimit);
    f32 high;
    if (spot) {
        high = ClampBetween((dir.z - CANE_AIM_LOW_HEIGHT) * CANE_AIM_HEIGHT_SCALE, 0.0f, 1.0f);
    } else {
        high = 1.0f;
    }
    if (g_aimBlendOverride >= 0.0f) {
        high = g_aimBlendOverride;
    }
    clips[CANE_SWING_CLIP_LOW].weight = 1.0f - high;
    clips[CANE_SWING_CLIP_HIGH].weight = high;
    SetBlendItemWeights(blend, sizeof(BlendItemSlot), CANE_SWING_CLIP_COUNT, clips);
    TakeAimTarget(self, spot);
    if (spot && self->state == PLAYER_STATE_STAND) {
        TurnPlayerAlong(self, dir);
    }
}

// Turns the player to the nearest spot ahead for a dive on the ground.
void AimPlayerDiveAhead(Player* self)
{
    AimSpot* spot;
    Vec4 dir;
    FindNearestAimSpotAhead(self, ATTACK_KIND_DIVE, &g_diveAimOffset, &spot, &dir, DIVE_AIM_LEAD_TIME,
                            DIVE_AIM_TURN_LIMIT);
    TurnTowardAimSpot(self, spot, dir);
}

// Turns the player to the nearest spot ahead for a jump attack.
void AimPlayerJumpAttackAhead(Player* self)
{
    AimSpot* spot;
    Vec4 dir;
    FindNearestAimSpotAhead(self, ATTACK_KIND_JUMP_ATTACK, &g_jumpAttackAimOffset, &spot, &dir, JUMP_ATTACK_AIM_LEAD_TIME,
                            JUMP_ATTACK_AIM_TURN_LIMIT);
    TurnTowardAimSpot(self, spot, dir);
}
