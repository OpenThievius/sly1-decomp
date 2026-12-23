// SPDX-License-Identifier: CC0-1.0
// The pose source that adds up the poses of the sources after it, and the player's cane: what it does (PlayerCaneMode),
// the combo of attacks on Square, and the turn to what an attack may hit.
#include "common.h"
#include "animation.h"
#include "placed_object.h"
#include "attack_kind.h"
#include "player_state.h"
#include "controllable.h"
#include "pad_record.h"
#include "pose_source.h"
#include "list_iter.h"
#include "vu0.h"
#include "mul_rotation.h"
#include "transform_object.h"
#include "path_curve_object.h"
#include "aim_blend_grid.h"
#include "game_clock.h"
#include "class_id.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/collider_contact.h"
#include "functions/matrix.h"
#include "functions/aim_blend_grid.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_aim.h"
#include "functions/state_walker.h"
#include "functions/character.h"
#include "functions/math_helpers.h"
#include "functions/sound_system.h"
#include "functions/aim_spot.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/class_descriptors.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "libm.h"
#include "scalar_math.h"
#include "sound_effect.h"
#include "sound_effect_id.h"

// Each cane mode's counterpart in the other stance, moving or standing.
struct CaneModeCounterparts {
    s32 mode[12];           // by PlayerCaneMode
    f32 unusedDuration;
};

// Whether a pose source in this mode has a pose to add.
#define POSE_MODE_GIVES_POSE(mode) ((mode) != POSE_SOURCE_MODE_UNSET && (mode) != POSE_SOURCE_MODE_END_OF_CHAIN)

#define CANE_REACH_DURATION 0.1f
#define SQUARE_PRESS_WINDOW 0.35f   // how long ago a Square press still starts an attack
#define AIM_SPOT_MAX_DISTANCE 300.0f    // from where the attack strikes
// A cane attack's aim: the turn limit (half a turn standing, about a quarter moving), how far ahead
// it looks, and the height band (from -50 over 110 units) that blends a low swing into a high one.
#define CANE_AIM_TURN_LIMIT_MOVING 1.6f
#define CANE_AIM_TURN_LIMIT_STANDING 3.15f
#define CANE_AIM_LEAD_TIME 0.15f
#define CANE_AIM_LOW_HEIGHT -50.0f
#define CANE_AIM_HEIGHT_SCALE 0.009090909f // 1 / 110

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

// The position of the owner at a time: its initial one plus the offsets of the next count pose sources that
// have a position, and the sum of their velocities.
void SumLayerPositions(LayerSumPoseSource* self, f32 t, Vec4* pos, Vec4* vel)
{
    ListFrame frame;
    Vec4 sourcePos;
    Vec4 sourceVel;
    Vec4 offset;
    PlacedObject* owner = self->owner;
    *pos = owner->initialPos;
    *vel = g_zeroVector;
    PoseSource* source = self;
    s32 left = self->count;
    while (left > 0) {
        source = source->link.next;
        if (!source) {
            break;
        }
        // The owner's own pose counts, but adds nothing.
        if (POSE_MODE_GIVES_POSE(source->positionMode)) {
            if (source->vt != &g_restPoseSourceMethods) {
                source->vt->getPosition(source, t, &sourcePos, &sourceVel);
                Vu0::Q(offset) = Vu0::Sub(Vu0::Q(sourcePos), Vu0::Q(owner->initialPos));
                Vu0::Q(*pos) = Vu0::Add(Vu0::Q(*pos), Vu0::Q(offset));
                Vu0::Q(*vel) = Vu0::Add(Vu0::Q(*vel), Vu0::Q(sourceVel));
            }
            left--;
        }
    }
}

// The same for the rotation: the owner's initial one turned by each source's own turn, and the spin.
void SumLayerRotations(LayerSumPoseSource* self, f32 t, Mat3* outRot, Vec4* outSpin)
{
    ListFrame frame;
    Mat3 ownerRot;
    Mat3 sourceRot;
    Mat3 turn;
    Vec4 sourceSpin;
    PlacedObject* owner = self->owner;
    *outRot = owner->initialRot;
    *outSpin = g_zeroVector;
    owner->descriptor()->applyFrameOffsetToPose(owner, outRot, NULL);
    ownerRot = *outRot;
    PoseSource* source = self;
    s32 left = self->count;
    while (left > 0) {
        source = source->link.next;
        if (!source) {
            break;
        }
        if (POSE_MODE_GIVES_POSE(source->rotationMode)) {
            if (source->vt != &g_restPoseSourceMethods) {
                source->vt->getRotation(source, t, &sourceRot, &sourceSpin);
                ComputeTurnBetweenRotations(&ownerRot, &sourceRot, &turn);
                *outRot = MulRotation(turn, *outRot);
                Vu0::Q(*outSpin) = Vu0::Rotate(turn, Vu0::Q(*outSpin));
                Vu0::Q(*outSpin) = Vu0::Add(Vu0::Q(*outSpin), Vu0::Q(sourceSpin));
            }
            left--;
        }
    }
}

// Changes what the player's cane does: lets go of what it held, and starts the new mode's clip and sound.
// An attack picks its side and stance, turns to the nearest thing to hit, and carries on the clip when only
// the stance changes.
void SetPlayerCaneMode(Player* self, s32 mode)
{
    s32 old = self->caneMode;
    if (old == mode) {
        return;
    }
    // A change of stance in the middle of an attack keeps the hitbox and the clip.
    s32 stanceChanged = 0;
    if (mode != PLAYER_CANE_MODE_NONE && old != PLAYER_CANE_MODE_NONE) {
        stanceChanged = mode == g_caneModeStanceCounterpart.mode[old];
    }
    Collider* hitbox = self->attackVolumes[ATTACK_VOLUME_CANE];
    if (hitbox && !stanceChanged) {
        hitbox->desc->removeFromParent(hitbox);
    }
    s32 releaseSound;
    self->pendingFlags &= ~PLAYER_PENDING_CANE_MODE;
    // Leave the old mode.
    switch (self->caneMode) {
    case PLAYER_CANE_MODE_HOOK:
        releaseSound = self->swingHook->releaseSound;
        goto playReleaseSound;
    case PLAYER_CANE_MODE_CLIMB:
        releaseSound = self->climbable->releaseSound;
    playReleaseSound:
        StartSoundEffect(releaseSound, NULL, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f, 0.0f,
                         NULL, NULL);
        // fall through
    case PLAYER_CANE_MODE_REACH:
        self->stateBits = 0;
        break;
    case PLAYER_CANE_MODE_FOREHAND_STANDING:
    case PLAYER_CANE_MODE_BACKHAND_STANDING:
    case PLAYER_CANE_MODE_FOREHAND_RECOIL:
    case PLAYER_CANE_MODE_BACKHAND_RECOIL:
        if (self->state == PLAYER_STATE_STAND) {
            TeleportStateWalker(self->stateWalker, PLAYER_WALKER_ENTRY_STAND);
        }
        break;
    case PLAYER_CANE_MODE_NONE:
        break;
    }
    // Enter the new one.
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
        anim = reach;
        sound = SOUND_EFFECT_CANE_REACH;
        speed = 0.0f;
        start = reach->sequences->ranges[1].start;
        self->stateBits = 0;
        self->releasedHook = NULL;
        self->releasedClimbable = NULL;
        self->caneModeEndTime = g_gameClock.time + CANE_REACH_DURATION;
        break;
    }
    case PLAYER_CANE_MODE_ATTACK: {
        // The side the cane is on now, so that the swings of a combo go back and forth.
        Vec4 tip;
        self->attackedObjectCount = 0;
        self->squarePressTime = -1.0f;
        TransformPointBetweenFrames(NULL, self, &self->caneTip->worldPos, &tip);
        u128 half = Vu0::Scalar(0.5f);
        Vu0::Q(tip) = Vu0::MulXSum(Vu0::Q(tip), half, Vu0::Q(self->rightHand->pos), half);
        if (self->state == PLAYER_STATE_STAND) {
            if (g_forceForehand == 0 && (g_forceBackhand != 0 || !(tip.y < 0.0f))) {
                mode = PLAYER_CANE_MODE_BACKHAND_STANDING;
                goto backhandStanding;
            }
            mode = PLAYER_CANE_MODE_FOREHAND_STANDING;
            goto forehandStanding;
        }
        if (g_forceForehand == 0 && (g_forceBackhand != 0 || !(tip.y < 0.0f))) {
            mode = PLAYER_CANE_MODE_BACKHAND;
            goto backhand;
        }
        mode = PLAYER_CANE_MODE_FOREHAND;
    }
    // fall through
    case PLAYER_CANE_MODE_FOREHAND:
        self->attackedObjectCount = 0;
        AimPlayerCaneAttackAhead(self, self->forehandClips, self->forehandBlend);
        sound = SOUND_EFFECT_CANE_SWING;
        delay = g_attackPoseDelay;
        anim = self->forehandBlend;
        self->caneModeEndTime = g_gameClock.time + g_forehandDuration;
        break;
    case PLAYER_CANE_MODE_BACKHAND:
    backhand:
        self->attackedObjectCount = 0;
        AimPlayerCaneAttackAhead(self, self->backhandClips, self->backhandBlend);
        sound = SOUND_EFFECT_CANE_SWING;
        delay = g_attackPoseDelay;
        anim = self->backhandBlend;
        self->caneModeEndTime = g_gameClock.time + g_backhandDuration;
        break;
    case PLAYER_CANE_MODE_FOREHAND_STANDING:
    forehandStanding:
        self->attackedObjectCount = 0;
        AimPlayerCaneAttackAhead(self, self->standingForehandClips, self->standingForehandBlend);
        sound = SOUND_EFFECT_CANE_SWING;
        delay = g_attackPoseDelay;
        anim = self->standingForehandBlend;
        if (FindGraphStateIndex(self->stateGraph, PLAYER_WALKER_ENTRY_STANDING_ATTACK) >= 0) {
            TeleportStateWalker(self->stateWalker, PLAYER_WALKER_ENTRY_STANDING_ATTACK);
        }
        self->caneModeEndTime = g_gameClock.time + g_forehandDuration;
        break;
    case PLAYER_CANE_MODE_BACKHAND_STANDING:
    backhandStanding:
        self->attackedObjectCount = 0;
        AimPlayerCaneAttackAhead(self, self->standingBackhandClips, self->standingBackhandBlend);
        sound = SOUND_EFFECT_CANE_SWING;
        delay = g_attackPoseDelay;
        anim = self->standingBackhandBlend;
        if (FindGraphStateIndex(self->stateGraph, PLAYER_WALKER_ENTRY_STANDING_ATTACK) >= 0) {
            TeleportStateWalker(self->stateWalker, PLAYER_WALKER_ENTRY_STANDING_ATTACK);
        }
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
    // The cane on his back takes the place of the one in his hand while he climbs.
    s32 wasClimbing = self->caneMode == PLAYER_CANE_MODE_CLIMB_RELEASE || self->caneMode == PLAYER_CANE_MODE_CLIMB;
    s32 isClimbing = mode == PLAYER_CANE_MODE_CLIMB_RELEASE || mode == PLAYER_CANE_MODE_CLIMB;
    if (wasClimbing != isClimbing) {
        if (mode == PLAYER_CANE_MODE_CLIMB_RELEASE || mode == PLAYER_CANE_MODE_CLIMB) {
            PlacedObject* cane = self->climbCane;
            cane->desc->addToParent(cane);
            cane = self->climbCane;
            cane->descriptor()->copyFrameFrom(cane, self->cane);
            cane = self->cane;
            cane->desc->removeFromParent(cane);
        } else {
            PlacedObject* cane = self->cane;
            cane->desc->addToParent(cane);
            cane = self->cane;
            cane->descriptor()->copyFrameFrom(cane, self->climbCane);
            cane = self->climbCane;
            cane->desc->removeFromParent(cane);
        }
    }
    self->caneMode = mode;
    self->caneModeStartTime = g_gameClock.time;
    self->caneReachPointCount = 0;
    ReplaceAnimationPlayer(anim, self, 1, &self->caneAnimPlayer, start, speed);
    if (delay != 0.0f) {
        // The parts the clip drives reach its pose by the end of the delay.
        TrackPoseSource* follower = (TrackPoseSource*)self->caneAnimPlayer->followers.head;
        while (follower) {
            if (follower->positionMode == POSE_SOURCE_MODE_RAMP) {
                follower->positionMode = POSE_SOURCE_MODE_RAMP_BY_END;
                follower->endTime = g_gameClock.time + delay;
            }
            if (follower->rotationMode == POSE_SOURCE_MODE_RAMP) {
                follower->rotationMode = POSE_SOURCE_MODE_RAMP_BY_END;
                follower->endTime = g_gameClock.time + delay;
            }
            follower = follower->playerLink.next;
        }
    }
    if (sound != SOUND_EFFECT_NONE) {
        StartSoundEffect(sound, NULL, NULL, &self->worldPos, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE, 1.0f, 0.0f,
                         0.0f, NULL, NULL);
    }
}

// Lets go of a target that has gone, and keeps a reaching cane pointed at its hook or climbable.
void UpdatePlayerAimTarget(Player* self)
{
    if (self->aimTarget && !IsObjectAttached(self->aimTarget)) {
        self->aimTarget = NULL;
        self->swingHook = NULL;
        if (self->caneMode != PLAYER_CANE_MODE_REACH) {
            return;
        }
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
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
        if (self->standingForehandBlend && self->standingBackhandBlend) {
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
        if (mayAttack && self->nextAttackAllowed != 0 && g_gameClock.time - self->squarePressTime < SQUARE_PRESS_WINDOW) {
            caneMode = PLAYER_CANE_MODE_ATTACK;
        }
        break;
    }
    SetPlayerCaneMode(self, caneMode);
}

// Finds the aim spot of an attack kind nearest to where the attack will strike: offset in the player's
// frame, leadTime from now, as he and the spot move. Only spots within maxAngle of his heading count, and a
// character's is preferred. outDir takes the way to it from where he will be.
void FindNearestAimSpotAhead(Player* self, s32 attackMask, Vec4* offset, AimSpot** outSpot, Vec4* outDir,
                             f32 leadTime, f32 maxAngle)
{
    ListFrame frame;
    Mat3 headingRot;
    Vec4 eye;
    Vec4 offsetNow;
    Vec4 offsetLater;
    Vec4 shift;
    Mat3 spotRot;
    Vec4 spotOrigin;
    Vec4 spotNow;
    Vec4 spotLater;
    Vec4 bestPoint;
    ObjectList* list = &g_aimSpotList.list;
    f32 bestDist = AIM_SPOT_MAX_DISTANCE;
    AimSpot* best = NULL;
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &headingRot);
    Vu0::Q(eye) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Scalar(leadTime));
    TransformPointBetweenFrames(self, NULL, offset, &offsetNow);
    Vu0::Q(offsetLater) = Vu0::Add(Vu0::Rotate(headingRot, Vu0::Q(*offset)), Vu0::Q(eye));
    Vu0::Q(shift) = Vu0::Sub(Vu0::Q(offsetLater), Vu0::Q(offsetNow));
    for (AimSpot* spot = (AimSpot*)list->head; spot; spot = (AimSpot*)spot->link.next) {
        Vec4 toSpot;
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
        if (spot->parent && spot->parent->root->desc->flags & CLASS_FLAG_CONTROLLABLE) {
            distance += g_characterAimBias;
        }
        if (distance < bestDist) {
            Vu0::Q(toSpot) = Vu0::Sub(Vu0::Q(spotNow), Vu0::Q(self->worldPos));
            f32 bearing = ArctangentOfRatio(toSpot.y, toSpot.x);
            f32 turn = WrapAngle(bearing - self->heading);
            if (fabsf(turn) > maxAngle) {
                continue;
            }
            best = spot;
            Vu0::Q(bestPoint) = Vu0::Sub(Vu0::Q(spotLater), Vu0::Q(eye));
            bestDist = distance;
        }
    }
    *outSpot = best;
    Vu0::Q(*outDir) = Vu0::Q(bestPoint);
}

// What FindNearestAimSpotAhead finds: the spot, or null, and the way to it.
struct NearestAhead {
    Vec4 dir;
    AimSpot* found;
};

// Aims a cane attack at the nearest spot ahead: blends the low swing into the high one by its height, and
// turns the player to it when he stands. With nothing to hit, he swings high.
void AimPlayerCaneAttackAhead(Player* self, BlendItemSlot* clips, BlendAnimation* blend)
{
    NearestAhead nearest;
    f32 turnLimit = CANE_AIM_TURN_LIMIT_MOVING;
    if (self->state == PLAYER_STATE_STAND) {
        turnLimit = CANE_AIM_TURN_LIMIT_STANDING;
    }
    FindNearestAimSpotAhead(self, ATTACK_KIND_CANE, &g_caneAttackAimOffset, &nearest.found, &nearest.dir,
                            CANE_AIM_LEAD_TIME, turnLimit);
    f32 high;
    if (nearest.found) {
        high = ClampBetween((nearest.dir.z - CANE_AIM_LOW_HEIGHT) * CANE_AIM_HEIGHT_SCALE, 0.0f, 1.0f);
    } else {
        high = 1.0f;
    }
    if (g_aimBlendOverride >= 0.0f) {
        high = g_aimBlendOverride;
    }
    clips[CANE_SWING_LOW].weight = 1.0f - high;
    clips[CANE_SWING_HIGH].weight = high;
    SetBlendItemWeights(blend, sizeof(BlendItemSlot), CANE_SWING_CLIP_COUNT, clips);
    self->swingHook = NULL;
    self->aimTarget = nearest.found;
    self->climbable = NULL;
    if (nearest.found && self->state == PLAYER_STATE_STAND) {
        self->heading = ArctangentOfRatio(nearest.dir.y, nearest.dir.x);
        TurnCharacterTowardHeading(self);
    }
}

// Makes the spot found the aim target and turns the player to it.
static inline void TurnTowardAimSpot(Player* self, NearestAhead& nearest)
{
    self->swingHook = NULL;
    self->aimTarget = nearest.found;
    self->climbable = NULL;
    if (nearest.found) {
        self->heading = ArctangentOfRatio(nearest.dir.y, nearest.dir.x);
        TurnCharacterTowardHeading(self);
    }
}

// Turns the player to the nearest spot ahead for a dive on the ground.
void AimPlayerDiveAhead(Player* self)
{
    NearestAhead nearest;
    FindNearestAimSpotAhead(self, ATTACK_KIND_DIVE, &g_diveAimOffset, &nearest.found, &nearest.dir, 0.25f, 1.0f);
    TurnTowardAimSpot(self, nearest);
}

// Turns the player to the nearest spot ahead for a jump attack.
void AimPlayerJumpAttackAhead(Player* self)
{
    NearestAhead nearest;
    FindNearestAimSpotAhead(self, ATTACK_KIND_JUMP_ATTACK, &g_jumpAttackAimOffset, &nearest.found, &nearest.dir, 0.25f, 3.15f);
    TurnTowardAimSpot(self, nearest);
}
