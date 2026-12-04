// SPDX-License-Identifier: CC0-1.0
// From 0x1C5F18 to 0x1C6F48: the two pose sources that sum their children's offsets and rotations,
// the player's aim, and the turn toward the nearest class 0x75 object ahead. Its name is ours,
// after the player's aim, which holds most of its code.
#include "common.h"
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
struct BaseObject;


extern f32 g_gameTime[];
extern u8 g_class75List[];
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
extern const T2195_Vt g_ownerPoseSourceMethods;

// The pose source that adds up the offsets of the attachments after it (D_0021A9A8): the number
// of them to take.
struct ChildPoseSource : Attachment {
    u8 pad18[0x1C - 0x18];  // 0x18
    s32 count;              // 0x1C
};

// Each cane mode's counterpart in the other stance (an attack moving or standing), and a float
// nothing reads.
struct CaneModeCounterparts { s32 mode[12]; f32 unread; };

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

// Gives the owner's position (v190) plus the offsets of the pose sources attached to it (each
// source's position minus the owner's) in *pos, and the sum of their second vectors in *vec, at
// time t.
void SumChildPoseOffsets(ChildPoseSource* self, f32 t, Vec4* pos, Vec4* vec)
{
    ListFrame frame;
    Vec4 a;
    Vec4 b;
    Vec4 d;
    PlacedObject* owner = self->owner;
    *pos = owner->v190;
    *vec = g_zeroVector;
    Attachment* c = self;
    s32 n = ((ChildPoseSource*)c)->count;
    if (n > 0) {
        c = c->link.next;
        while (c != 0) {
            if ((u8)(c->mode0 + 1) >= 2) {
                if (c->vt != &g_ownerPoseSourceMethods) {
                    c->vt->getPos(c, t, &a, &b);
                    Vu0::Q(d) = Vu0::Sub(Vu0::Q(a), Vu0::Q(owner->v190));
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
    Vu0::Vec r0 = Vu0::Vec::Of(r.r[0]);
    Vu0::Vec r1 = Vu0::Vec::Of(r.r[1]);
    Vu0::Vec r2 = Vu0::Vec::Of(r.r[2]);
    Vu0::Q(t.r[0]) = Vu0::RotateRowsTied(r0, r1, r2, Vu0::Vec::Of(m.r[0])).q;
    out.r[0] = t.r[0];
    Vu0::Q(t.r[1]) = Vu0::RotateRowsTied(r0, r1, r2, Vu0::Vec::Of(m.r[1])).q;
    out.r[1] = t.r[1];
    Vu0::Q(t.r[2]) = Vu0::RotateRowsTied(r0, r1, r2, Vu0::Vec::Of(m.r[2])).q;
    out.r[2] = t.r[2];
}

// Gives the owner's rotation combined with the rotations of the pose sources attached to it (each
// applied in turn, relative to the owner's own) in *outRot, and the matching vector in *outVec,
// at time t.
void CombineChildPoseRotations(ChildPoseSource* self, Mat3* outRot, Vec4* outVec, f32 t)
{
    ListFrame frame;
    Mat3 saved;
    Mat3 tmpRot;
    Mat3 m;
    Vec4 tmpVec;
    PlacedObject* owner = self->owner;
    *outRot = owner->m1A0;
    *outVec = g_zeroVector;
    owner->desc02()->m29(owner, outRot, 0);
    saved = *outRot;
    Attachment* c = self;
    s32 n = ((ChildPoseSource*)c)->count;
    if (n > 0) {
        c = c->link.next;
        while (c != 0) {
            if ((u8)(c->mode1 + 1) >= 2) {
                if (c->vt != &g_ownerPoseSourceMethods) {
                    c->vt->getRot(c, t, &tmpRot, &tmpVec);
                    MultiplyMatrices3x3(&saved, &tmpRot, &m);
                    *outRot = RotateRowsBy(m, *outRot);
                    Vu0::Q(*outVec) = Vu0::Rotate(m, Vu0::Q(*outVec));
                    Vu0::Q(*outVec) = Vu0::Add(Vu0::Q(*outVec), Vu0::Q(tmpVec));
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

// An item of an animation player's list (func_001C61E0): two byte states and a time.
struct AimPlayerItem {
    u8 pad0[0x10];
    s8 state10;             // 0x10
    s8 state11;             // 0x11
    u8 pad12[0x18 - 0x12];
    f32 time;               // 0x18
    u8 pad1C[0x20 - 0x1C];
    AimPlayerItem* next;    // 0x20
};

// The animation player the aim keeps at Player+0x2244.
struct AimPlayer {
    u8 pad0[8];
    BlendAnimationView* anim;             // 0x08
    u8 pad0C[0x14 - 0x0C];
    f32 time;               // 0x14
    f32 speed;              // 0x18
    f32 rate;               // 0x1C
    u8 pad20[0x44 - 0x20];
    AimPlayerItem* items;   // 0x44
};

struct AimSlotObject;
typedef void (*AimSlotFn)(AimSlotObject* self);
// Slot 35 (CopyPlacedObjectFrame) takes the other object.
typedef void (*AimSlotCopyFn)(AimSlotObject* self, void* other);
struct AimSlotObject { AimSlotFn* vt; };

struct AimSoundSource { u8 pad0[0xAC]; s32 fAC; };
struct AimSoundPoint { u8 pad0[0x54]; s32 f54; };
struct AimTarget { u8 pad0[0x3E4]; BlendAnimationView* f3E4; };

struct PlayingSound;
void StartSoundEffect(s32 id, PlayingSound** out, BaseObject* p2, Vec4* p3,
                   f32 fa, f32 fb, f32 fc, f32 fd, f32 fe, f32* p4, U64P* p5);
struct StateGraph;
struct TwoBlendWeights;
extern f32 g_attackItemDelay;
extern f32 g_attackADuration;
extern f32 g_attackBDuration;
extern s32 g_forceAttackA;
extern s32 g_forceAttackB;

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
    s32 chained = 0;
    if (state != PLAYER_CANE_MODE_NONE && old != PLAYER_CANE_MODE_NONE) {
        chained = state == g_caneModeStanceCounterpart.mode[old];
    }
    AimSlotObject* hold = (AimSlotObject*)self->slotObjects[0];
    if (hold != 0 && chained == 0) {
        hold->vt[7](hold);
    }
    s32 id;
    self->pendingFlags &= ~2;
    switch (self->caneMode) {
    case PLAYER_CANE_MODE_HOOK:
        id = ((AimSoundSource*)self->boundObject)->fAC;
        goto play;
    case PLAYER_CANE_MODE_CLIMB:
        id = ((AimSoundPoint*)self->aimCurve)->f54;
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
            TeleportStateWalker((StateWalker*)self->stateWalker, 0x146);
        }
        break;
    case PLAYER_CANE_MODE_NONE:
        break;
    }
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
        BlendAnimationView* g = ((AimTarget*)self->aimGrid)->f3E4;
        anim = g;
        sound = 13;
        speed = 0.0f;
        start = g->pC0->p8->f8;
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
        TransformPointBetweenFrames(0, self, &((PlacedObject*)self->f23D4)->v140, &v);
        Vu0::Vec h = Vu0::Vec::Scalar(0.5f);
        Vu0::Q(v) = Vu0::MulXSum(Vu0::Vec::Of(v), h, Vu0::Vec::Of(((PlacedObject*)self->f61C)->pos), h).q;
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
        SetPlayerClass75AheadBlend(self, (TwoBlendWeights*)self->attackBlendA, self->attackAnimA);
        sound = 11;
        delay = g_attackItemDelay;
        anim = self->attackAnimA;
        self->caneModeEndTime = g_gameClock.time + g_attackADuration;
        break;
    case PLAYER_CANE_MODE_ATTACK_B:
    aim5:
        self->foundNodeCount = 0;
        SetPlayerClass75AheadBlend(self, (TwoBlendWeights*)self->attackBlendB, self->attackAnimB);
        sound = 11;
        delay = g_attackItemDelay;
        anim = self->attackAnimB;
        self->caneModeEndTime = g_gameClock.time + g_attackBDuration;
        break;
    case PLAYER_CANE_MODE_ATTACK_A_STANDING:
    aim6:
        self->foundNodeCount = 0;
        SetPlayerClass75AheadBlend(self, (TwoBlendWeights*)self->attackBlendAStanding, (void*)self->attackAnimAStanding);
        sound = 11;
        delay = g_attackItemDelay;
        anim = (void*)self->attackAnimAStanding;
        if (FindStateEntryIndex((StateGraph*)self->stateGraph, 0x14F) >= 0) {
            TeleportStateWalker((StateWalker*)self->stateWalker, 0x14F);
        }
        self->caneModeEndTime = g_gameClock.time + g_attackADuration;
        break;
    case PLAYER_CANE_MODE_ATTACK_B_STANDING:
    aim7:
        self->foundNodeCount = 0;
        SetPlayerClass75AheadBlend(self, (TwoBlendWeights*)self->attackBlendBStanding, (void*)self->attackAnimBStanding);
        sound = 11;
        delay = g_attackItemDelay;
        anim = (void*)self->attackAnimBStanding;
        if (FindStateEntryIndex((StateGraph*)self->stateGraph, 0x14F) >= 0) {
            TeleportStateWalker((StateWalker*)self->stateWalker, 0x14F);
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
    if (chained != 0) {
        f32 s = ((AimPlayer*)self->caneAnimPlayer)->speed;
        start = ((AimPlayer*)self->caneAnimPlayer)->time;
        if (s == 0.0f) {
            if (start == 0.0f) {
                speed = -1.0f;
            } else if (start == ((AimPlayer*)self->caneAnimPlayer)->anim->blendedDuration) {
                speed = 1.0f;
            }
        } else {
            speed = s;
        }
        sound = -1;
        speed /= ((AimPlayer*)self->caneAnimPlayer)->rate;
    } else {
        self->nextAttackAllowed = 0;
    }
    s32 wasPair = self->caneMode == PLAYER_CANE_MODE_CLIMB_RELEASE || self->caneMode == PLAYER_CANE_MODE_CLIMB;
    s32 isPair = state == PLAYER_CANE_MODE_CLIMB_RELEASE || state == PLAYER_CANE_MODE_CLIMB;
    if (wasPair != isPair) {
        if (state == PLAYER_CANE_MODE_CLIMB_RELEASE || state == PLAYER_CANE_MODE_CLIMB) {
            AimSlotObject* a = (AimSlotObject*)self->f23D8;
            a->vt[6](a);
            a = (AimSlotObject*)self->f23D8;
            ((AimSlotCopyFn)a->vt[35])(a, self->f23D0);
            a = (AimSlotObject*)self->f23D0;
            a->vt[7](a);
        } else {
            AimSlotObject* a = (AimSlotObject*)self->f23D0;
            a->vt[6](a);
            a = (AimSlotObject*)self->f23D0;
            ((AimSlotCopyFn)a->vt[35])(a, self->f23D8);
            a = (AimSlotObject*)self->f23D8;
            a->vt[7](a);
        }
    }
    self->caneMode = state;
    self->caneModeStartTime = g_gameClock.time;
    self->boundsPointCount = 0;
    ReplaceAnimationPlayer((Animation*)anim, self, 1, (AnimationPlayer**)&self->caneAnimPlayer, start, speed);
    if (delay != 0.0f) {
        AimPlayerItem* it = ((AimPlayer*)self->caneAnimPlayer)->items;
        if (it != 0) {
            do {
                if (it->state10 == 3) {
                    it->state10 = 6;
                    it->time = g_gameClock.time + delay;
                }
                if (it->state11 == 3) {
                    it->state11 = 6;
                    it->time = g_gameClock.time + delay;
                }
                it = it->next;
            } while (it != 0);
        }
    }
    if (sound != -1) {
        StartSoundEffect(sound, 0, 0, &self->v140, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
    }
}


// Drops the aim target when it is no longer attached (leaving the cane mode with it when the
// cane was reaching), then, while it reaches, keeps tracking the target object, or else the aim
// curve's point, through the aim grid.
void UpdatePlayerAimTarget(Player* s)
{
    if (s->aimTarget != 0 && IsObjectAttached((BaseObject*)s->aimTarget) == 0) {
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
    void* p = s->aimTarget;
    if (p != 0) {
        TrackAimTargetObject(s, s->aimGrid, p);
        return;
    }
    if (s->aimCurve != 0) {
        TrackAimTargetPoint(s, s->aimGrid, (PathCurveObject*)s->aimCurve, &s->aimCurvePos);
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
        self->squarePressTime = g_gameTime[0];
tail:
    s32 st = self->caneMode;
    if (st == PLAYER_CANE_MODE_NONE) {
        if (flag != 0) {
            if (g_gameTime[0] - self->squarePressTime < 0.35f) st = PLAYER_CANE_MODE_ATTACK;
        }
    } else if (st >= PLAYER_CANE_MODE_NONE) {
        if (st < PLAYER_CANE_MODE_RECOIL_A) {
            if (st >= PLAYER_CANE_MODE_ATTACK_A) {
                if (flag != 0 && self->nextAttackAllowed != 0) {
                    if (g_gameTime[0] - self->squarePressTime < 0.35f) st = PLAYER_CANE_MODE_ATTACK;
                }
            }
        }
    }
    SetPlayerCaneMode(self, st);
}

// Finds the class 75 object nearest the player's line of sight: for each object in the list
// (whose mask matches mode) it measures the distance from the object's segment (its position to
// its moved point) to the line ahead of the player, within 300 units and within b radians of the
// heading, and gives the best object in *found and the vector to its hit point in dir.
void FindNearestClass75Ahead(Player* self, s32 mode, void* tbl, void** found, f32* dir, f32 a, f32 b)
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
    u8* list = g_class75List;
    f32 bestDist = 300.0f;
    Class75Object* best = 0;
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &rot);
    {
        Vec4 k;
        Vu0::Q(k) = Vu0::FromFloat(a);
        Vu0::Q(eye) = Vu0::MulAddX(Vu0::Q(self->pos), Vu0::Q(self->v150), Vu0::Q(k));
    }
    TransformPointBetweenFrames(self, 0, (Vec4*)tbl, &here);
    Vu0::Q(world) = Vu0::Add(Vu0::Rotate(rot, Vu0::Q(*(Vec4*)tbl)), Vu0::Q(eye));
    Vu0::Q(local) = Vu0::Sub(Vu0::Q(world), Vu0::Q(here));
    for (Class75Object* n = *(Class75Object**)list; n != 0; n = *(Class75Object**)&n->link) {
        Vec4 bestDir;
        f32 hit[2];
        if ((n->count & mode) == 0) {
            continue;
        }
        ComputeObjectFrameAtTime((PlacedObject*)n->parent, 0, a, &objOrigin, &objRot, 0, 0);
        GetObjectWorldPosition(n, &delta);
        Vu0::Q(delta) = Vu0::Add(Vu0::Q(delta), Vu0::Q(local));
        Vu0::Q(hitPoint) = Vu0::Add(Vu0::Rotate(objRot, Vu0::Q(*(Vec4*)&n->pos)), Vu0::Q(objOrigin));
        MeasurePointToSegment(&world, &delta, &hitPoint, &hit[0], &hit[1]);
        if (n->parent != 0) {
            if (((PlacedObject*)n->parent)->root->desc->flags & 8) {
                hit[1] = hit[1] + g_aimHitDistanceBias;
            }
        }
        if (hit[1] < bestDist) {
            Vu0::Q(bestDir) = Vu0::Sub(Vu0::Q(delta), Vu0::Q(self->v140));
            f32 ang = ArctangentOfRatio(bestDir.y, bestDir.x);
            f32 diff = WrapAngle(ang - self->heading);
            if (__builtin_fabsf(diff) > b) {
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

// What FindNearestClass75Ahead finds: the direction to the nearest class 0x75 object ahead
// and the object, 0 for none.
struct NearestAhead {
    f32 dir[4];
    void* found;
};
// Two entries of a blend record, 0xC bytes apart, whose weights func_001399F8 takes.
struct TwoBlendWeights { f32 a; u8 pad[0xC - 4]; f32 b; };

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// Sets the weights of a two-entry aim blend from the nearest class 75 object ahead (the higher it
// is relative to the eye, the more of the second entry; all of it when there is none); remembers
// that object as the aim target and, in state 0, turns the player toward it.
void SetPlayerClass75AheadBlend(Player* s, TwoBlendWeights* out, void* ctx)
{
    NearestAhead fr;
    f32 k = 1.60000002f;
    if (s->state == 0) {
        k = 3.1500001f;
    }
    FindNearestClass75Ahead(s, 2, g_aimBlendSearchOffset, &fr.found, fr.dir, 0.150000006f, k);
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

// On entering PLAYER_STATE_DIVE: the same turn with search mask 8, offset 250 and a last limit
// argument of 1.0 (3.15 for mask 4).
void AimPlayerDiveAhead(Player* self)
{
    NearestAhead t;
    FindNearestClass75Ahead(self, 8, g_aimTurnSearchOffset8, &t.found, t.dir, 0.25f, 1.0f);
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
    FindNearestClass75Ahead(self, 4, g_aimTurnSearchOffset4, &t.found, t.dir, 0.25f, 3.15f);
    self->boundObject = 0;
    self->aimTarget = t.found;
    self->aimCurve = 0;
    if (t.found != 0) {
        self->heading = ArctangentOfRatio(t.dir[1], t.dir[0]);
        TurnColliderTowardHeading(self);
    }
}
