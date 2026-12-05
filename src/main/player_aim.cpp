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
struct TwoBlendWeights { f32 a; u8 pad[0xC - 4]; f32 b; };

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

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

// Gives the owner's initialPos plus the offsets of the pose sources attached to it (each
// source's position minus the owner's) in *pos, and the sum of their second vectors in *vec, at
// time t.
void SumChildPoseOffsets(ChildPoseSource* self, f32 t, Vec4* pos, Vec4* vec)
{
    ListFrame frame;
    Vec4 a;
    Vec4 b;
    Vec4 d;
    PlacedObject* owner = self->owner;
    *pos = owner->initialPos;
    *vec = g_zeroVector;
    Attachment* c = self;
    s32 n = ((ChildPoseSource*)c)->count;
    if (n > 0) {
        c = c->link.next;
        while (c != 0) {
            if ((u8)(c->positionMode + 1) >= 2) {
                if (c->vt != &g_ownerPoseSourceMethods) {
                    c->vt->getPos(c, t, &a, &b);
                    Vu0::Q(d) = Vu0::Sub(Vu0::Q(a), Vu0::Q(owner->initialPos));
                    Vu0::Q(*pos) = Vu0::Add(Vu0::Q(*pos), Vu0::Q(d));
                    Vu0::Q(*vec) = Vu0::Add(Vu0::Q(*vec), Vu0::Q(b));
                }
                n--;
            }
            if (n <= 0) {
                break;
            }
            c = c->link.next;
        }
    }
}

// The rows of m, each turned by r, returned by value (g++'s named return value): r's rows are
// read once, and each row goes to the result as soon as it is made.
static inline Mat3 RotateRowsBy(const Mat3& r, const Mat3& m) return out
{
    Mat3 t;
    Vu0::Vec row0 = Vu0::Vec::Of(r.r[0]);
    Vu0::Vec row1 = Vu0::Vec::Of(r.r[1]);
    Vu0::Vec row2 = Vu0::Vec::Of(r.r[2]);
    Vu0::Q(t.r[0]) = Vu0::RotateRowsTied(row0, row1, row2, Vu0::Vec::Of(m.r[0])).q;
    out.r[0] = t.r[0];
    Vu0::Q(t.r[1]) = Vu0::RotateRowsTied(row0, row1, row2, Vu0::Vec::Of(m.r[1])).q;
    out.r[1] = t.r[1];
    Vu0::Q(t.r[2]) = Vu0::RotateRowsTied(row0, row1, row2, Vu0::Vec::Of(m.r[2])).q;
    out.r[2] = t.r[2];
}

// Gives the owner's rotation combined with the rotations of the pose sources attached to it (each
// applied in turn, relative to the owner's own) in *outRot, and the matching vector in *outVec,
// at time t.
void CombineChildPoseRotations(ChildPoseSource* self, Mat3* outRot, Vec4* outVec, f32 t)
{
    ListFrame frame;
    Mat3 saved;
    Mat3 sourceRot;
    Mat3 m;
    Vec4 sourceVec;
    PlacedObject* owner = self->owner;
    *outRot = owner->initialRot;
    *outVec = g_zeroVector;
    owner->desc02()->applyFrameOffsetToPose(owner, outRot, 0);
    saved = *outRot;
    Attachment* c = self;
    s32 n = ((ChildPoseSource*)c)->count;
    if (n > 0) {
        c = c->link.next;
        while (c != 0) {
            if ((u8)(c->rotationMode + 1) >= 2) {
                if (c->vt != &g_ownerPoseSourceMethods) {
                    c->vt->getRot(c, t, &sourceRot, &sourceVec);
                    MultiplyMatrices3x3(&saved, &sourceRot, &m);
                    *outRot = RotateRowsBy(m, *outRot);
                    Vu0::Q(*outVec) = Vu0::Rotate(m, Vu0::Q(*outVec));
                    Vu0::Q(*outVec) = Vu0::Add(Vu0::Q(*outVec), Vu0::Q(sourceVec));
                }
                n--;
            }
            if (n <= 0) {
                break;
            }
            c = c->link.next;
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
    s32 id;
    self->pendingFlags &= ~2;
    // Leaving the old mode: let go of a hook or climbable (its sound), or step the walker back to
    // standing after a standing attack.
    switch (self->caneMode) {
    case PLAYER_CANE_MODE_HOOK:
        id = self->boundObject->releaseSound;
        goto play;
    case PLAYER_CANE_MODE_CLIMB:
        id = self->aimCurve->releaseSound;
    play:
        StartSoundEffect(id, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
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
        BlendAnimationView* g = self->aimGrid->blendAnimation;
        anim = g;
        sound = 13;
        speed = 0.0f;
        start = g->sequences->p8->f8;
        self->stateBits = 0;
        self->previousBoundObject = 0;
        self->previousAimCurve = 0;
        self->caneModeEndTime = g_gameClock.time + 0.1f;
        break;
    }
    case PLAYER_CANE_MODE_ATTACK: {
        Vec4 v;
        self->foundNodeCount = 0;
        self->squarePressTime = -1.0f;
        TransformPointBetweenFrames(0, self, &((PlacedObject*)self->caneTip)->worldPos, &v);
        Vu0::Vec h = Vu0::Vec::Scalar(0.5f);
        Vu0::Q(v) = Vu0::MulXSum(Vu0::Vec::Of(v), h, Vu0::Vec::Of(((PlacedObject*)self->armPartB)->pos), h).q;
        if (self->state == PLAYER_STATE_STAND) {
            if (g_forceAttackA != 0) {
                state = PLAYER_CANE_MODE_ATTACK_A_STANDING;
                goto aim6;
            }
            if (g_forceAttackB != 0) {
                state = PLAYER_CANE_MODE_ATTACK_B_STANDING;
                goto aim7;
            }
            if (v.y < 0.0f) {
                state = PLAYER_CANE_MODE_ATTACK_A_STANDING;
                goto aim6;
            }
            state = PLAYER_CANE_MODE_ATTACK_B_STANDING;
            goto aim7;
        } else {
            if (g_forceAttackA != 0) {
                state = PLAYER_CANE_MODE_ATTACK_A;
                goto aim4;
            }
            if (g_forceAttackB != 0) {
                state = PLAYER_CANE_MODE_ATTACK_B;
                goto aim5;
            }
            if (v.y < 0.0f) {
                state = PLAYER_CANE_MODE_ATTACK_A;
                goto aim4;
            }
            state = PLAYER_CANE_MODE_ATTACK_B;
            goto aim5;
        }
    }
    case PLAYER_CANE_MODE_ATTACK_A:
    aim4:
        self->foundNodeCount = 0;
        AimPlayerCaneAttackAhead(self, (TwoBlendWeights*)self->attackBlendA, self->attackAnimA);
        sound = 11;
        delay = g_attackItemDelay;
        anim = self->attackAnimA;
        self->caneModeEndTime = g_gameClock.time + g_attackADuration;
        break;
    case PLAYER_CANE_MODE_ATTACK_B:
    aim5:
        self->foundNodeCount = 0;
        AimPlayerCaneAttackAhead(self, (TwoBlendWeights*)self->attackBlendB, self->attackAnimB);
        sound = 11;
        delay = g_attackItemDelay;
        anim = self->attackAnimB;
        self->caneModeEndTime = g_gameClock.time + g_attackBDuration;
        break;
    case PLAYER_CANE_MODE_ATTACK_A_STANDING:
    aim6:
        self->foundNodeCount = 0;
        AimPlayerCaneAttackAhead(self, (TwoBlendWeights*)self->attackBlendAStanding, (void*)self->attackAnimAStanding);
        sound = 11;
        delay = g_attackItemDelay;
        anim = (void*)self->attackAnimAStanding;
        if (FindStateEntryIndex((StateGraph*)self->stateGraph, PLAYER_WALKER_ENTRY_STANDING_ATTACK) >= 0) {
            TeleportStateWalker((StateWalker*)self->stateWalker, PLAYER_WALKER_ENTRY_STANDING_ATTACK);
        }
        self->caneModeEndTime = g_gameClock.time + g_attackADuration;
        break;
    case PLAYER_CANE_MODE_ATTACK_B_STANDING:
    aim7:
        self->foundNodeCount = 0;
        AimPlayerCaneAttackAhead(self, (TwoBlendWeights*)self->attackBlendBStanding, (void*)self->attackAnimBStanding);
        sound = 11;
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
        f32 s = self->caneAnimPlayer->speed;
        start = self->caneAnimPlayer->time;
        if (s == 0.0f) {
            if (start == 0.0f) {
                speed = -1.0f;
            } else if (start == self->caneAnimPlayer->anim->length) {
                speed = 1.0f;
            }
        } else {
            speed = s;
        }
        sound = -1;
        speed /= self->caneAnimPlayer->speedScale;
    } else {
        self->nextAttackAllowed = 0;
    }
    // Climbing modes swap the cane for the climbing cane, and back.
    s32 wasPair = self->caneMode == PLAYER_CANE_MODE_CLIMB_RELEASE || self->caneMode == PLAYER_CANE_MODE_CLIMB;
    s32 isPair = state == PLAYER_CANE_MODE_CLIMB_RELEASE || state == PLAYER_CANE_MODE_CLIMB;
    if (wasPair != isPair) {
        if (state == PLAYER_CANE_MODE_CLIMB_RELEASE || state == PLAYER_CANE_MODE_CLIMB) {
            PlacedObject* a = self->climbCane;
            a->desc->addToParent(a);
            a = self->climbCane;
            a->desc02()->copyFrameFrom(a, self->cane);
            a = self->cane;
            a->desc->removeFromParent(a);
        } else {
            PlacedObject* a = self->cane;
            a->desc->addToParent(a);
            a = self->cane;
            a->desc02()->copyFrameFrom(a, self->climbCane);
            a = self->climbCane;
            a->desc->removeFromParent(a);
        }
    }
    self->caneMode = state;
    self->caneModeStartTime = g_gameClock.time;
    self->boundsPointCount = 0;
    ReplaceAnimationPlayer((Animation*)anim, self, 1, &self->caneAnimPlayer, start, speed);
    if (delay != 0.0f) {
        // Delays the end of each attachment the animation drives (its position and orientation
        // modes 3 become 6).
        TrackFollowAttachment* it = (TrackFollowAttachment*)self->caneAnimPlayer->followers.head;
        if (it != 0) {
            do {
                if (it->positionMode == 3) {
                    it->positionMode = 6;
                    it->endTime = g_gameClock.time + delay;
                }
                if (it->rotationMode == 3) {
                    it->rotationMode = 6;
                    it->endTime = g_gameClock.time + delay;
                }
                it = (TrackFollowAttachment*)it->playerLink.lo;
            } while (it != 0);
        }
    }
    if (sound != -1) {
        StartSoundEffect(sound, 0, 0, &self->worldPos, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
}

// Drops the aim target when it is no longer attached (leaving the cane mode with it when the
// cane was reaching), then, while it reaches, keeps tracking the target object, or else the aim
// curve's point, through the aim grid.
void UpdatePlayerAimTarget(Player* s)
{
    if (s->aimTarget != 0 && IsObjectAttached(s->aimTarget) == 0) {
        s32 v = s->caneMode;
        s->aimTarget = 0;
        s->boundObject = 0;
        if (v != PLAYER_CANE_MODE_REACH) {
            return;
        }
        SetPlayerCaneMode(s, PLAYER_CANE_MODE_NONE);
    }
    if (s->caneMode != PLAYER_CANE_MODE_REACH) {
        return;
    }
    AimSpot* p = s->aimTarget;
    if (p != 0) {
        TrackAimTargetObject(s, s->aimGrid, p);
        return;
    }
    if (s->aimCurve != 0) {
        TrackAimTargetPoint(s, s->aimGrid, s->aimCurve, &s->aimCurvePos);
    }
}

// The player's reaction to Square: on a hook a press lets go (the player falls), standing turns a
// moving attack into its standing counterpart; then a press less than 0.35 s ago starts a cane
// attack, from no mode or, while the next attack is allowed, from an attack (the combo), unless
// the state forbids it.
void HandlePlayerSquareButton(Player* self, PadRecord* other)
{
    s32 flag = 1;
    s32 held = other->flags & PAD_BUTTON_SQUARE;
    // What the state allows: swinging lets go on a press, most states allow no attack, standing
    // switches a running attack to its standing form.
    switch (self->state) {
    case PLAYER_STATE_SWING:
        if (held == 0) goto tail;
        flag = 0;
        SetPlayerState(self, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        break;
    case PLAYER_STATE_CONTEXT:
        if (self->contextMode < PLAYER_CONTEXT_MODE_REACH) {
            if (self->contextMode >= PLAYER_CONTEXT_MODE_RAIL) break;
        }
        flag = 0;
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
        flag = 0;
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
    if (held != 0)
        self->squarePressTime = g_gameClock.time;
tail:
    // A recent press starts an attack, from no mode or as the next hit of a combo.
    s32 st = self->caneMode;
    if (st == PLAYER_CANE_MODE_NONE) {
        if (flag != 0) {
            if (g_gameClock.time - self->squarePressTime < 0.35f) st = PLAYER_CANE_MODE_ATTACK;
        }
    } else if (st >= PLAYER_CANE_MODE_NONE) {
        if (st < PLAYER_CANE_MODE_RECOIL_A) {
            if (st >= PLAYER_CANE_MODE_ATTACK_A) {
                if (flag != 0 && self->nextAttackAllowed != 0) {
                    if (g_gameClock.time - self->squarePressTime < 0.35f) st = PLAYER_CANE_MODE_ATTACK;
                }
            }
        }
    }
    SetPlayerCaneMode(self, st);
}

// Finds the aim spot nearest the player's line of sight: for each spot that answers to the attack
// kind it measures the distance from the spot's segment (its position to where its frame will
// be after leadTime) to the line ahead of the player (from the offset, moved by the velocity
// over leadTime), within 300 units and within maxAngle radians of the heading, and gives the
// best spot in *found and the vector to its hit point in dir.
void FindNearestAimSpotAhead(Player* self, s32 attackMask, void* offset, AimSpot** found, f32* dir, f32 leadTime, f32 maxAngle)
{
    ListFrame frame;
    Mat3 rot;
    Vec4 eye;
    Vec4 here;
    Vec4 world;
    Vec4 local;
    Mat3 objRot;
    Vec4 objOrigin;
    Vec4 delta;
    Vec4 hitPoint;
    Vec4 bestPoint;
    ObjectList* list = &g_aimSpotList.list;
    f32 bestDist = 300.0f;
    AimSpot* best = 0;
    // The eye: the player's offset point where he will be after leadTime.
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &rot);
    {
        Vec4 k;
        Vu0::Q(k) = Vu0::FromFloat(leadTime);
        Vu0::Q(eye) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->velocity), Vu0::Q(k));
    }
    TransformPointBetweenFrames(self, 0, (Vec4*)offset, &here);
    Vu0::Q(world) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(*(Vec4*)offset)), Vu0::Q(eye));
    Vu0::Q(local) = Vu0::Sub(Vu0::Q(world), Vu0::Q(here));
    // Each spot of the attack kind: its distance from the eye's line (biased for spots on objects
    // whose root has flag 8), within the turn limit.
    for (AimSpot* n = (AimSpot*)list->head; n != 0; n = *(AimSpot**)&n->link) {
        Vec4 bestDir;
        f32 hit[2];
        if ((n->attackMask & attackMask) == 0) {
            continue;
        }
        ComputeObjectFrameAtTime((PlacedObject*)n->parent, 0, leadTime, &objOrigin, &objRot, 0, 0);
        GetObjectWorldPosition(n, &delta);
        Vu0::Q(delta) = Vu0::Add(Vu0::Q(delta), Vu0::Q(local));
        Vu0::Q(hitPoint) = Vu0::Add(Vu0::Rotate(objRot, Vu0::Q(n->pos)), Vu0::Q(objOrigin));
        MeasurePointToSegment(&world, &delta, &hitPoint, &hit[0], &hit[1]);
        if (n->parent != 0) {
            if (((PlacedObject*)n->parent)->root->desc->flags & 8) {
                hit[1] = hit[1] + g_aimHitDistanceBias;
            }
        }
        if (hit[1] < bestDist) {
            Vu0::Q(bestDir) = Vu0::Sub(Vu0::Q(delta), Vu0::Q(self->worldPos));
            f32 ang = ArctangentOfRatio(bestDir.y, bestDir.x);
            f32 diff = WrapAngle(ang - self->heading);
            if (__builtin_fabsf(diff) > maxAngle) {
                continue;
            }
            best = n;
            Vu0::Q(bestPoint) = Vu0::Sub(Vu0::Q(hitPoint), Vu0::Q(eye));
            bestDist = hit[1];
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
void AimPlayerCaneAttackAhead(Player* s, TwoBlendWeights* out, void* ctx)
{
    NearestAhead fr;
    f32 k = 1.60000002f;
    if (s->state == 0) {
        k = 3.1500001f;
    }
    FindNearestAimSpotAhead(s, ATTACK_KIND_CANE, g_aimBlendSearchOffset, &fr.found, fr.dir, 0.150000006f, k);
    f32 t;
    if (fr.found != 0) {
        f32 v = (fr.dir[2] - -50.0f) * 0.0090909088f;
        f32 hi = 1.0f;
        f32 lo = 0.0f;
        if (v < lo) {
            t = lo;
        } else if (hi < v) {
            t = 1.0f;
        } else {
            t = v;
        }
    } else {
        t = 1.0f;
    }
    if (g_aimBlendOverride >= 0.0f) {
        t = g_aimBlendOverride;
    }
    out->a = 1.0f - t;
    out->b = t;
    SetBlendItemWeights((BlendAnimationView*)ctx, 0xC, 2, out);
    s->boundObject = 0;
    s->aimTarget = fr.found;
    s->aimCurve = 0;
    if (fr.found != 0 && s->state == 0) {
        s->heading = ArctangentOfRatio(fr.dir[1], fr.dir[0]);
        TurnColliderTowardHeading(s);
    }
}

// On entering PLAYER_STATE_DIVE: turns the player toward the nearest dive aim spot ahead (offset
// 250, a quarter second ahead, within 1 radian) and makes it the aim target.
void AimPlayerDiveAhead(Player* self)
{
    NearestAhead t;
    FindNearestAimSpotAhead(self, ATTACK_KIND_DIVE, g_aimTurnSearchOffset8, &t.found, t.dir, 0.25f, 1.0f);
    self->boundObject = 0;
    self->aimTarget = t.found;
    self->aimCurve = 0;
    if (t.found != 0) {
        self->heading = ArctangentOfRatio(t.dir[1], t.dir[0]);
        TurnColliderTowardHeading(self);
    }
}

// On entering PLAYER_SUBSTATE_JUMP_ATTACK: looks for the nearest class 0x75 object ahead (search
// mask 4, offset 125) and, if one is found,
// turns the player's heading toward it; it also records the object as the aim target and clears
// the aim curve.
void AimPlayerJumpAttackAhead(Player* self)
{
    NearestAhead t;
    FindNearestAimSpotAhead(self, ATTACK_KIND_JUMP_ATTACK, g_aimTurnSearchOffset4, &t.found, t.dir, 0.25f, 3.15f);
    self->boundObject = 0;
    self->aimTarget = t.found;
    self->aimCurve = 0;
    if (t.found != 0) {
        self->heading = ArctangentOfRatio(t.dir[1], t.dir[0]);
        TurnColliderTowardHeading(self);
    }
}
