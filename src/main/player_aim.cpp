// SPDX-License-Identifier: CC0-1.0
// From 0x1C5F18 to 0x1C6F48: the two pose sources that sum their children's offsets and rotations,
// the player's aim, and the turn toward the nearest class 0x75 object ahead. Its name is ours,
// after the player's aim, which holds most of its code.
#include "common.h"
#include "animation.h"
#include "object_event.h"
#include "player_state.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "fpu.h"
#include "globals.h"
#include "pad_record.h"
#include "attachment.h"
#include "list_iter.h"
#include "vu0.h"
#include "transform_object.h"
#include "path_curve_object.h"
#include "aim_blend_grid.h"
#include "game_clock.h"
#include "class_id.h"
#include "functions/base_object.h"
#include "functions/blend_animation.h"
#include "functions/collider_contact.h"
#include "functions/matrix.h"
#include "functions/object_gatherer.h"
#include "functions/oscillator.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/player_aim.h"
#include "functions/state_walker.h"
#include "functions/turning_collider.h"
#include "functions/warp_menu.h"
#include "functions/sound_system.h"

// The pose source that adds up the offsets of the attachments after it (g_childSumPoseSourceMethods): the number
// of them to take.
struct ChildPoseSource : Attachment {
    u8 pad18[0x1C - 0x18];  // 0x18
    s32 count;              // 0x1C
};

// Each cane mode's counterpart in the other stance (an attack moving or standing), and a float
// nothing reads.
struct CaneModeCounterparts { s32 mode[12]; f32 unread; };

// Two entries of a blend record, 0xC bytes apart, whose weights SetBlendItemWeights takes.
struct TwoBlendWeights { f32 first; u8 pad[0xC - 4]; f32 second; };

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// Pose source modes (Attachment::positionMode, rotationMode) this file tests, the values of
// pose_source.cpp's PoseSourceMode.
enum {
    POSE_SOURCE_MODE_UNSET = -1,        // look further down the attachment chain
    POSE_SOURCE_MODE_END_OF_CHAIN = 0,  // the owner's own pose
    POSE_SOURCE_MODE_RAMP = 3,          // approached at a ramped speed
    POSE_SOURCE_MODE_RAMP_BY_END = 6,   // ramped, fast enough to arrive by the end time
};

// True when an attachment's pose mode gives a pose: neither unset nor the end of the chain.
// (An inline function with the same test was tried: it adds an instruction to each loop.)
#define POSE_MODE_GIVES_POSE(mode) ((u8)((mode) - POSE_SOURCE_MODE_UNSET) >= 2)

#define SOUND_CANE_SWING 11     // a cane attack's swing [inference]
#define SOUND_CANE_REACH 13     // reaching for a hook or climbable [inference]

#define CANE_REACH_DURATION 0.1f
#define SQUARE_PRESS_WINDOW 0.35f   // how long ago a Square press still starts an attack
#define AIM_SPOT_MAX_DISTANCE 300.0f
// A cane attack's aim: the turn limit (half a turn standing, about a quarter moving), how far ahead
// it looks, and the height band (from -50 over 110 units) that blends a low swing into a high one.
#define CANE_AIM_TURN_LIMIT_MOVING 1.60000002f
#define CANE_AIM_TURN_LIMIT_STANDING 3.1500001f
#define CANE_AIM_LEAD_TIME 0.150000006f
#define CANE_AIM_LOW_HEIGHT -50.0f
#define CANE_AIM_HEIGHT_SCALE 0.0090909088f // 1 / 110

// The file's .data, in retail's order.
f32 g_attackItemDelay = 0.06666667f;
f32 g_attackADuration = 0.16666667f;
f32 g_attackBDuration = 0.116666675f;
CaneModeCounterparts g_caneModeStanceCounterpart = { { PLAYER_CANE_MODE_NONE, PLAYER_CANE_MODE_NONE, PLAYER_CANE_MODE_NONE, PLAYER_CANE_MODE_NONE,
    PLAYER_CANE_MODE_ATTACK_A_STANDING, PLAYER_CANE_MODE_ATTACK_B_STANDING, PLAYER_CANE_MODE_ATTACK_A, PLAYER_CANE_MODE_ATTACK_B,
    PLAYER_CANE_MODE_NONE, PLAYER_CANE_MODE_NONE, PLAYER_CANE_MODE_NONE, PLAYER_CANE_MODE_NONE }, 0.15f };
float g_aimHitDistanceBias = -250.0f;
f32 g_aimBlendOverride = -1.0f;
f32 g_aimBlendSearchOffset[4] = { 175.0f, 0.0f, 0.0f, 0.0f };
f32 g_aimTurnSearchOffset8[4] = { 250.0f, 0.0f, 125.0f, 0.0f };
f32 g_aimTurnSearchOffset4[4] = { 125.0f, 0.0f, 0.0f, 0.0f };
s32 g_forceAttackA = 0;
s32 g_forceAttackB = 0;

// Gives the owner's initialPos plus the offsets of the count pose sources attached after this one
// that give a position (each source's position minus the owner's) in *pos, and the sum of their
// velocities in *vel, at time t.
void SumChildPoseOffsets(ChildPoseSource* self, f32 t, Vec4* pos, Vec4* vel)
{
    ListFrame frame;
    Vec4 sourcePos;
    Vec4 sourceVel;
    Vec4 offset;
    PlacedObject* owner = self->owner;
    *pos = owner->initialPos;
    *vel = g_zeroVector;
    Attachment* source = self;
    s32 left = ((ChildPoseSource*)source)->count;
    if (left > 0) {
        source = source->link.next;
        while (source != 0) {
            // Each source that gives a position counts; the owner's own pose adds nothing.
            if (POSE_MODE_GIVES_POSE(source->positionMode)) {
                if (source->vt != &g_ownerPoseSourceMethods) {
                    source->vt->getPos(source, t, &sourcePos, &sourceVel);
                    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(sourcePos), Vu0::Q(owner->initialPos));
                    Vu0::Q(*pos) = Vu0::Add(Vu0::Q(*pos), Vu0::Q(offset));
                    Vu0::Q(*vel) = Vu0::Add(Vu0::Q(*vel), Vu0::Q(sourceVel));
                }
                left--;
            }
            if (left <= 0) {
                break;
            }
            source = source->link.next;
        }
    }
}

// The rows of rows, each turned by rotation, returned by value (g++'s named return value):
// rotation's rows are read once, and each row goes to the result as soon as it is made.
static inline Mat3 RotateRowsBy(const Mat3& rotation, const Mat3& rows) return out
{
    Mat3 turned;
    Vu0::Vec row0 = Vu0::Vec::Of(rotation.r[0]);
    Vu0::Vec row1 = Vu0::Vec::Of(rotation.r[1]);
    Vu0::Vec row2 = Vu0::Vec::Of(rotation.r[2]);
    Vu0::Q(turned.r[0]) = Vu0::RotateRowsTied(row0, row1, row2, Vu0::Vec::Of(rows.r[0])).q;
    out.r[0] = turned.r[0];
    Vu0::Q(turned.r[1]) = Vu0::RotateRowsTied(row0, row1, row2, Vu0::Vec::Of(rows.r[1])).q;
    out.r[1] = turned.r[1];
    Vu0::Q(turned.r[2]) = Vu0::RotateRowsTied(row0, row1, row2, Vu0::Vec::Of(rows.r[2])).q;
    out.r[2] = turned.r[2];
}

// Gives the owner's rotation combined with the rotations of the count pose sources attached after
// this one that give a rotation (each applied in turn, relative to the owner's own) in *outRot,
// and the matching angular velocity in *outSpin, at time t.
void CombineChildPoseRotations(ChildPoseSource* self, Mat3* outRot, Vec4* outSpin, f32 t)
{
    ListFrame frame;
    Mat3 ownerRot;
    Mat3 sourceRot;
    Mat3 turn;
    Vec4 sourceSpin;
    PlacedObject* owner = self->owner;
    *outRot = owner->initialRot;
    *outSpin = g_zeroVector;
    owner->desc02()->applyFrameOffsetToPose(owner, outRot, 0);
    ownerRot = *outRot;
    Attachment* source = self;
    s32 left = ((ChildPoseSource*)source)->count;
    if (left > 0) {
        source = source->link.next;
        while (source != 0) {
            if (POSE_MODE_GIVES_POSE(source->rotationMode)) {
                if (source->vt != &g_ownerPoseSourceMethods) {
                    // The source's rotation, taken relative to the owner's, turns the result.
                    source->vt->getRot(source, t, &sourceRot, &sourceSpin);
                    MultiplyMatrices3x3(&ownerRot, &sourceRot, &turn);
                    *outRot = RotateRowsBy(turn, *outRot);
                    Vu0::Q(*outSpin) = Vu0::Rotate(turn, Vu0::Q(*outSpin));
                    Vu0::Q(*outSpin) = Vu0::Add(Vu0::Q(*outSpin), Vu0::Q(sourceSpin));
                }
                left--;
            }
            if (left <= 0) {
                break;
            }
            source = source->link.next;
        }
    }
}

// Changes what the player's cane does (PlayerCaneMode): leaves the old mode (the hook's or the
// climbable's sound, the held slot object, the state walker), picks the animation, sound, delay
// and end time of the new one (the attacks blend toward the nearest class 75 object ahead;
// PLAYER_CANE_MODE_ATTACK picks the side by the cane's point and the stance by the player's
// state), continues the animation when the new mode is the old one's stance counterpart, and
// starts it.
void SetPlayerCaneMode(Player* self, s32 state)
{
    s32 old = self->caneMode;
    if (old == state) {
        return;
    }
    // A switch between a mode and its stance counterpart keeps the cane's hitbox and animation.
    s32 chained = 0;
    if (state != PLAYER_CANE_MODE_NONE && old != PLAYER_CANE_MODE_NONE) {
        chained = state == g_caneModeStanceCounterpart.mode[old];
    }
    Collider* hitbox = self->attackVolumes[ATTACK_VOLUME_CANE];
    if (hitbox != 0 && chained == 0) {
        hitbox->desc->removeFromParent(hitbox);
    }
    s32 releaseSound;
    // A pending cane mode change is dropped (PLAYER_PENDING_CANE_MODE, player.cpp).
    self->pendingFlags &= ~2;
    // Leaving the old mode: let go of a hook or climbable (its sound), or step the walker back to
    // standing after a standing attack.
    switch (self->caneMode) {
    // (The hook and the climbable share the sound call through a label: a conditional sound id
    // and two separate calls were tried, and both change the code.)
    case PLAYER_CANE_MODE_HOOK:
        releaseSound = self->boundObject->releaseSound;
        goto playReleaseSound;
    case PLAYER_CANE_MODE_CLIMB:
        releaseSound = self->aimCurve->releaseSound;
    playReleaseSound:
        StartSoundEffect(releaseSound, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    case PLAYER_CANE_MODE_REACH:
        self->stateBits = 0;
        break;
    case PLAYER_CANE_MODE_ATTACK_A_STANDING:
    case PLAYER_CANE_MODE_ATTACK_B_STANDING:
    case PLAYER_CANE_MODE_RECOIL_A:
    case PLAYER_CANE_MODE_RECOIL_B:
        if (self->state == PLAYER_STATE_STAND) {
            TeleportStateWalker((StateWalker*)self->stateWalker, PLAYER_WALKER_ENTRY_STAND);
        }
        break;
    case PLAYER_CANE_MODE_NONE:
        break;
    }
    // Entering the new mode: its animation, sound, delay and end time. A cane attack picks its
    // side by where the cane's tip is (or a forced side) and its stance by the player's state.
    f32 start = 0.0f;
    void* anim = 0;
    f32 speed = 1.0f;
    f32 delay = 0.0f;
    s32 sound = -1;
    switch (state) {
    case PLAYER_CANE_MODE_NONE:
        self->aimTarget = 0;
        self->boundObject = 0;
        self->aimCurve = 0;
        break;
    case PLAYER_CANE_MODE_HOOK:
        self->stateBits = 0;
        break;
    case PLAYER_CANE_MODE_CLIMB:
        self->stateBits = 0;
        break;
    case PLAYER_CANE_MODE_CLIMB_GRAB:
        self->stateBits = 0;
        anim = self->climbGrabAnim;
        break;
    case PLAYER_CANE_MODE_CLIMB_RELEASE:
        self->stateBits = 0;
        anim = self->climbReleaseAnim;
        break;
    case PLAYER_CANE_MODE_REACH: {
        RuntimeAnimation* reach = self->aimGrid->blendAnimation;
        anim = reach;
        sound = SOUND_CANE_REACH;
        speed = 0.0f;
        start = reach->sequences->pairs[1].a;
        self->stateBits = 0;
        self->previousBoundObject = 0;
        self->previousAimCurve = 0;
        self->caneModeEndTime = g_gameClock.time + CANE_REACH_DURATION;
        break;
    }
    case PLAYER_CANE_MODE_ATTACK: {
        // Each choice jumps into its attack's case below (choosing the mode before the switch was
        // tried: it changes the code).
        Vec4 tip;
        self->foundNodeCount = 0;
        self->squarePressTime = -1.0f;
        TransformPointBetweenFrames(0, self, &((PlacedObject*)self->caneTip)->worldPos, &tip);
        Vu0::Vec half = Vu0::Vec::Scalar(0.5f);
        Vu0::Q(tip) = Vu0::MulXSum(Vu0::Vec::Of(tip), half, Vu0::Vec::Of(((PlacedObject*)self->armPartB)->pos), half).q;
        if (self->state == PLAYER_STATE_STAND) {
            if (g_forceAttackA != 0) {
                state = PLAYER_CANE_MODE_ATTACK_A_STANDING;
                goto attackAStanding;
            }
            if (g_forceAttackB != 0) {
                state = PLAYER_CANE_MODE_ATTACK_B_STANDING;
                goto attackBStanding;
            }
            if (tip.y < 0.0f) {
                state = PLAYER_CANE_MODE_ATTACK_A_STANDING;
                goto attackAStanding;
            }
            state = PLAYER_CANE_MODE_ATTACK_B_STANDING;
            goto attackBStanding;
        } else {
            if (g_forceAttackA != 0) {
                state = PLAYER_CANE_MODE_ATTACK_A;
                goto attackA;
            }
            if (g_forceAttackB != 0) {
                state = PLAYER_CANE_MODE_ATTACK_B;
                goto attackB;
            }
            if (tip.y < 0.0f) {
                state = PLAYER_CANE_MODE_ATTACK_A;
                goto attackA;
            }
            state = PLAYER_CANE_MODE_ATTACK_B;
            goto attackB;
        }
    }
    case PLAYER_CANE_MODE_ATTACK_A:
    attackA:
        self->foundNodeCount = 0;
        AimPlayerCaneAttackAhead(self, (TwoBlendWeights*)self->attackBlendA, self->attackAnimA);
        sound = SOUND_CANE_SWING;
        delay = g_attackItemDelay;
        anim = self->attackAnimA;
        self->caneModeEndTime = g_gameClock.time + g_attackADuration;
        break;
    case PLAYER_CANE_MODE_ATTACK_B:
    attackB:
        self->foundNodeCount = 0;
        AimPlayerCaneAttackAhead(self, (TwoBlendWeights*)self->attackBlendB, self->attackAnimB);
        sound = SOUND_CANE_SWING;
        delay = g_attackItemDelay;
        anim = self->attackAnimB;
        self->caneModeEndTime = g_gameClock.time + g_attackBDuration;
        break;
    case PLAYER_CANE_MODE_ATTACK_A_STANDING:
    attackAStanding:
        self->foundNodeCount = 0;
        AimPlayerCaneAttackAhead(self, (TwoBlendWeights*)self->attackBlendAStanding, (void*)self->attackAnimAStanding);
        sound = SOUND_CANE_SWING;
        delay = g_attackItemDelay;
        anim = (void*)self->attackAnimAStanding;
        if (FindStateEntryIndex((StateGraph*)self->stateGraph, PLAYER_WALKER_ENTRY_STANDING_ATTACK) >= 0) {
            TeleportStateWalker((StateWalker*)self->stateWalker, PLAYER_WALKER_ENTRY_STANDING_ATTACK);
        }
        self->caneModeEndTime = g_gameClock.time + g_attackADuration;
        break;
    case PLAYER_CANE_MODE_ATTACK_B_STANDING:
    attackBStanding:
        self->foundNodeCount = 0;
        AimPlayerCaneAttackAhead(self, (TwoBlendWeights*)self->attackBlendBStanding, (void*)self->attackAnimBStanding);
        sound = SOUND_CANE_SWING;
        delay = g_attackItemDelay;
        anim = (void*)self->attackAnimBStanding;
        if (FindStateEntryIndex((StateGraph*)self->stateGraph, PLAYER_WALKER_ENTRY_STANDING_ATTACK) >= 0) {
            TeleportStateWalker((StateWalker*)self->stateWalker, PLAYER_WALKER_ENTRY_STANDING_ATTACK);
        }
        self->caneModeEndTime = g_gameClock.time + g_attackBDuration;
        break;
    case PLAYER_CANE_MODE_RECOIL_A:
        anim = self->recoilAnimA;
        break;
    case PLAYER_CANE_MODE_RECOIL_B:
        anim = self->recoilAnimB;
        break;
    }
    // A stance switch carries on the animation where it was.
    if (chained != 0) {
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
        sound = -1;
        speed /= self->caneAnimPlayer->speedScale;
    } else {
        self->nextAttackAllowed = 0;
    }
    // Climbing modes swap the cane for the climbing cane, and back.
    s32 wasClimbing = self->caneMode == PLAYER_CANE_MODE_CLIMB_RELEASE || self->caneMode == PLAYER_CANE_MODE_CLIMB;
    s32 isClimbing = state == PLAYER_CANE_MODE_CLIMB_RELEASE || state == PLAYER_CANE_MODE_CLIMB;
    if (wasClimbing != isClimbing) {
        if (state == PLAYER_CANE_MODE_CLIMB_RELEASE || state == PLAYER_CANE_MODE_CLIMB) {
            PlacedObject* cane = self->climbCane;
            cane->desc->addToParent(cane);
            cane = self->climbCane;
            cane->desc02()->copyFrameFrom(cane, self->cane);
            cane = self->cane;
            cane->desc->removeFromParent(cane);
        } else {
            PlacedObject* cane = self->cane;
            cane->desc->addToParent(cane);
            cane = self->cane;
            cane->desc02()->copyFrameFrom(cane, self->climbCane);
            cane = self->climbCane;
            cane->desc->removeFromParent(cane);
        }
    }
    self->caneMode = state;
    self->caneModeStartTime = g_gameClock.time;
    self->boundsPointCount = 0;
    ReplaceAnimationPlayer((Animation*)anim, self, 1, &self->caneAnimPlayer, start, speed);
    if (delay != 0.0f) {
        // Delays the end of each attachment the animation drives: a ramped pose must now arrive by
        // the end of the delay.
        TrackFollowAttachment* follower = (TrackFollowAttachment*)self->caneAnimPlayer->followers.head;
        if (follower != 0) {
            do {
                if (follower->positionMode == POSE_SOURCE_MODE_RAMP) {
                    follower->positionMode = POSE_SOURCE_MODE_RAMP_BY_END;
                    follower->endTime = g_gameClock.time + delay;
                }
                if (follower->rotationMode == POSE_SOURCE_MODE_RAMP) {
                    follower->rotationMode = POSE_SOURCE_MODE_RAMP_BY_END;
                    follower->endTime = g_gameClock.time + delay;
                }
                follower = (TrackFollowAttachment*)follower->playerLink.lo;
            } while (follower != 0);
        }
    }
    if (sound != -1) {
        StartSoundEffect(sound, 0, 0, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
}

// Drops the aim target when it is no longer attached (leaving the cane mode with it when the
// cane was reaching), then, while it reaches, keeps tracking the target object, or else the aim
// curve's point, through the aim grid.
void UpdatePlayerAimTarget(Player* self)
{
    if (self->aimTarget != 0 && IsObjectAttached(self->aimTarget) == 0) {
        s32 caneMode = self->caneMode;
        self->aimTarget = 0;
        self->boundObject = 0;
        if (caneMode != PLAYER_CANE_MODE_REACH) {
            return;
        }
        SetPlayerCaneMode(self, PLAYER_CANE_MODE_NONE);
    }
    if (self->caneMode != PLAYER_CANE_MODE_REACH) {
        return;
    }
    AimSpot* target = self->aimTarget;
    if (target != 0) {
        TrackAimTargetObject(self, self->aimGrid, target);
        return;
    }
    if (self->aimCurve != 0) {
        TrackAimTargetPoint(self, self->aimGrid, self->aimCurve, &self->aimCurvePos);
    }
}

// The player's reaction to Square: on a hook a press lets go (the player falls), standing turns a
// moving attack into its standing counterpart; then a press less than SQUARE_PRESS_WINDOW ago
// starts a cane attack, from no mode or, while the next attack is allowed, from an attack (the
// combo), unless the state forbids it.
void HandlePlayerSquareButton(Player* self, PadRecord* pad)
{
    s32 mayAttack = 1;
    s32 pressed = pad->flags & PAD_BUTTON_SQUARE;
    // What the state allows: swinging lets go on a press, most states allow no attack, standing
    // switches a running attack to its standing form.
    switch (self->state) {
    case PLAYER_STATE_SWING:
        if (pressed == 0) break;
        mayAttack = 0;
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        break;
    case PLAYER_STATE_CONTEXT:
        if (self->contextMode < PLAYER_CONTEXT_MODE_REACH) {
            if (self->contextMode >= PLAYER_CONTEXT_MODE_RAIL) break;
        }
        mayAttack = 0;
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
        if (self->attackAnimAStanding != 0 && self->attackAnimBStanding != 0) {
            switch (self->caneMode) {
            case PLAYER_CANE_MODE_ATTACK_A:
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_ATTACK_A_STANDING);
                break;
            case PLAYER_CANE_MODE_ATTACK_B:
                SetPlayerCaneMode(self, PLAYER_CANE_MODE_ATTACK_B_STANDING);
                break;
            }
        }
        break;
    }
    if (pressed != 0)
        self->squarePressTime = g_gameClock.time;
    // A recent press starts an attack, from no mode or as the next hit of a combo (an inline
    // helper for the press test was tried: it compiles to a longer function).
    s32 caneMode = self->caneMode;
    if (caneMode == PLAYER_CANE_MODE_NONE) {
        if (mayAttack != 0) {
            if (g_gameClock.time - self->squarePressTime < SQUARE_PRESS_WINDOW) caneMode = PLAYER_CANE_MODE_ATTACK;
        }
    } else if (caneMode >= PLAYER_CANE_MODE_NONE) {
        if (caneMode < PLAYER_CANE_MODE_RECOIL_A) {
            if (caneMode >= PLAYER_CANE_MODE_ATTACK_A) {
                if (mayAttack != 0 && self->nextAttackAllowed != 0) {
                    if (g_gameClock.time - self->squarePressTime < SQUARE_PRESS_WINDOW) caneMode = PLAYER_CANE_MODE_ATTACK;
                }
            }
        }
    }
    SetPlayerCaneMode(self, caneMode);
}

// Finds the aim spot nearest the player's line of sight: for each spot that answers to the attack
// kind it measures the distance from the spot's segment (its position to where its frame will
// be after leadTime) to the line ahead of the player (from the offset, moved by the velocity
// over leadTime), within 300 units and within maxAngle radians of the heading, and gives the
// best spot in *found and the vector to its hit point in dir.
void FindNearestAimSpotAhead(Player* self, s32 attackMask, void* offset, AimSpot** found, f32* dir, f32 leadTime, f32 maxAngle)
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
    AimSpot* best = 0;
    // The eye: the player's offset point where he will be after leadTime, and how far that is
    // from the offset point now.
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &headingRot);
    {
        Vec4 lead;
        Vu0::Q(lead) = Vu0::FromFloat(leadTime);
        Vu0::Q(eye) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Q(lead));
    }
    TransformPointBetweenFrames(self, 0, (Vec4*)offset, &offsetNow);
    Vu0::Q(offsetLater) = Vu0::Add(Vu0::Rotate(headingRot, Vu0::Q(*(Vec4*)offset)), Vu0::Q(eye));
    Vu0::Q(shift) = Vu0::Sub(Vu0::Q(offsetLater), Vu0::Q(offsetNow));
    // Each spot of the attack kind: its distance from the eye's line (biased for spots on
    // switched colliders), within the turn limit.
    for (AimSpot* spot = (AimSpot*)list->head; spot != 0; spot = *(AimSpot**)&spot->link) {
        Vec4 toSpot;
        f32 measure[2]; // the segment parameter and the distance
        if ((spot->attackMask & attackMask) == 0) {
            continue;
        }
        ComputeObjectFrameAtTime((PlacedObject*)spot->parent, 0, leadTime, &spotOrigin, &spotRot, 0, 0);
        GetObjectWorldPosition(spot, &spotNow);
        Vu0::Q(spotNow) = Vu0::Add(Vu0::Q(spotNow), Vu0::Q(shift));
        Vu0::Q(spotLater) = Vu0::Add(Vu0::Rotate(spotRot, Vu0::Q(spot->pos)), Vu0::Q(spotOrigin));
        MeasurePointToSegment(&offsetLater, &spotNow, &spotLater, &measure[0], &measure[1]);
        if (spot->parent != 0) {
            if (((PlacedObject*)spot->parent)->root->desc->flags & CLASS_FLAG_SWITCHED_COLLIDER) {
                measure[1] = measure[1] + g_aimHitDistanceBias;
            }
        }
        if (measure[1] < bestDist) {
            Vu0::Q(toSpot) = Vu0::Sub(Vu0::Q(spotNow), Vu0::Q(self->worldPos));
            f32 bearing = ArctangentOfRatio(toSpot.y, toSpot.x);
            f32 turn = WrapAngle(bearing - self->heading);
            if (__builtin_fabsf(turn) > maxAngle) {
                continue;
            }
            best = spot;
            Vu0::Q(bestPoint) = Vu0::Sub(Vu0::Q(spotLater), Vu0::Q(eye));
            bestDist = measure[1];
        }
    }
    *found = best;
    Vu0::Q(*(Vec4*)dir) = Vu0::Q(bestPoint);
}

// What FindNearestAimSpotAhead finds: the direction to the nearest aim spot ahead and the spot,
// 0 for none.
struct NearestAhead {
    f32 dir[4];
    AimSpot* found;
};

// Aims a cane attack: sets the weights of its two-entry blend from the nearest aim spot ahead (the
// higher it is relative to the eye, the more of the second entry, an upward swing; all of it when
// there is none); remembers that spot as the aim target and, standing, turns the player toward
// it.
void AimPlayerCaneAttackAhead(Player* self, TwoBlendWeights* out, void* blend)
{
    NearestAhead nearest;
    f32 turnLimit = CANE_AIM_TURN_LIMIT_MOVING;
    if (self->state == PLAYER_STATE_STAND) {
        turnLimit = CANE_AIM_TURN_LIMIT_STANDING;
    }
    FindNearestAimSpotAhead(self, ATTACK_KIND_CANE, g_aimBlendSearchOffset, &nearest.found, nearest.dir, CANE_AIM_LEAD_TIME, turnLimit);
    // The share of the high swing: the spot's height over the band, clamped to 0..1.
    f32 high;
    if (nearest.found != 0) {
        f32 height = (nearest.dir[2] - CANE_AIM_LOW_HEIGHT) * CANE_AIM_HEIGHT_SCALE;
        // (The bounds are held in locals: literal bounds in the tests compile longer.)
        f32 one = 1.0f;
        f32 zero = 0.0f;
        if (height < zero) {
            high = zero;
        } else if (one < height) {
            high = 1.0f;
        } else {
            high = height;
        }
    } else {
        high = 1.0f;
    }
    if (g_aimBlendOverride >= 0.0f) {
        high = g_aimBlendOverride;
    }
    out->first = 1.0f - high;
    out->second = high;
    SetBlendItemWeights((RuntimeAnimation*)blend, sizeof(TwoBlendWeights) - sizeof(f32), 2, out);
    self->boundObject = 0;
    self->aimTarget = nearest.found;
    self->aimCurve = 0;
    if (nearest.found != 0 && self->state == PLAYER_STATE_STAND) {
        self->heading = ArctangentOfRatio(nearest.dir[1], nearest.dir[0]);
        TurnColliderTowardHeading(self);
    }
}

// Makes the spot found the aim target (with no bound object or aim curve) and turns the player
// toward it.
static inline void TurnTowardAimSpot(Player* self, NearestAhead& nearest)
{
    self->boundObject = 0;
    self->aimTarget = nearest.found;
    self->aimCurve = 0;
    if (nearest.found != 0) {
        self->heading = ArctangentOfRatio(nearest.dir[1], nearest.dir[0]);
        TurnColliderTowardHeading(self);
    }
}

// On entering PLAYER_STATE_DIVE: turns the player toward the nearest dive aim spot ahead (offset
// 250, a quarter second ahead, within 1 radian) and makes it the aim target.
void AimPlayerDiveAhead(Player* self)
{
    NearestAhead nearest;
    FindNearestAimSpotAhead(self, ATTACK_KIND_DIVE, g_aimTurnSearchOffset8, &nearest.found, nearest.dir, 0.25f, 1.0f);
    TurnTowardAimSpot(self, nearest);
}

// On entering PLAYER_SUBSTATE_JUMP_ATTACK: turns the player toward the nearest jump attack aim
// spot ahead (offset 125, a quarter second ahead, within half a turn) and makes it the aim target.
void AimPlayerJumpAttackAhead(Player* self)
{
    NearestAhead nearest;
    FindNearestAimSpotAhead(self, ATTACK_KIND_JUMP_ATTACK, g_aimTurnSearchOffset4, &nearest.found, nearest.dir, 0.25f, 3.15f);
    TurnTowardAimSpot(self, nearest);
}
