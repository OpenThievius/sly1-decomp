// SPDX-License-Identifier: CC0-1.0
// The file from 0x180EB0 to 0x182470 (its .rodata from 0x24B164, its .data from 0x2640B0): class
// 0x72's three list methods, the mode walker (class 0x1A) and its spinning sprite element. It
// ends where the path-speed collider begins (path_speed_collider.cpp), a cut by role only, which
// that file's head explains. One file between an exact edge and a chosen one; it could be
// several (class 0x72's methods have no role in common with the walker). Its name is ours, after
// the mode walker, which holds most of its code.
#include "common.h"
#include "pad_record.h"
#include "game_clock.h"
#include "hit_request.h"
#include "hit_kind.h"
#include "player_state.h"
#include "vu0.h"
#include "list_iter.h"
#include "screen_element.h"
#include "switched_collider.h"
#include "path_curve_object.h"
#include "cone_volume.h"
#include "world.h"
#include "masked_collider.h"
#include "object_link.h"
#include "message_body.h"
#include "shapes.h"
#include "game_progress.h"
#include "globals.h"
#include "script_value.h"
#include "fpu.h"
#include "collider.h"
#include "state_walker.h"
#include "asm_func.h"
#include "transform_object.h"
#include "attachment.h"
#include "ramp_profile.h"
#include "path_curve.h"
#include "clamp_helper.h"
#include "collider_pose.h"
#include "value_range.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/game_progress.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/path_follower.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/pooled_object.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/turning_collider.h"
#include "functions/warp_menu.h"
#include "functions/world.h"
#include "functions/zone_collider.h"
#include "functions/anim_record.h"
#include "functions/heap.h"

// A pad record's stick and buttons (PadRecord's 0x40, 0x44, 0xA8 and 0xAA: pad_record.h's ranges
// clash with this file's view of g_unitRange).
struct PadStick {
    u8 pad00[0x40];
    f32 x;                  // 0x40
    f32 y;                  // 0x44
    u8 pad48[0xA8 - 0x48];
    u16 held;               // 0xA8: ControlModeWalker tests 0x80
    u16 pressed;            // 0xAA: ControlModeWalker tests and clears 0x40
};

struct SpritePackets {
    s32 count;
    u8* data;               // the quadwords, a GIF tag first
};

struct SpriteIcon {
    u8 pad00[0x1C];
    SpritePackets* packets;     // 0x1C
};

typedef void (*FrameFn)(void* self, Mat3* m);

extern u8 g_modeWalkerScreenPoint[];
extern f32 g_frameStep;

void SetModeWalkerMode(ModeWalker* self, s32 n);
void LaunchPlayerFromModeWalker(void* walker, void* player);
void SteerWalkerAimAtNearestTarget(AimReticle* self, PadStick* pad);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
extern "C" f32 Cosine(f32 x);

// The file's .data, 0x2640B0 to 0x264230, in retail's order. GCC puts an object of eight bytes
// or more on 8, so the words after g_walkerButtonPressWindow, g_modeWalkerRotationSpring and g_modeWalkerLaunchApexHeight are padding: the three
// vectors at 0x264160 are on 16 (Vec4; TransformPointBetweenFrames loads g_modeWalkerLaunchPoint with lqc2).
ObjectLink g_modeWalkerLinks[10] = {
    { 0, 0x35D, 0xBB8 }, { 4, 0x363, 0xBC0 }, { 4, 0x364, 0xBC4 }, { 4, 0x60, 0xBCC }, { 4, 0x365, 0xBC8 },
    { 2, 0x161, 0x588 }, { 2, 0x162, 0x58C }, { 2, 0x163, 0x590 }, { 4, 0x160, 0x584 }, { 7, 0x366, 0xC08 }
};
f32 g_walkerButtonPressWindow = 0.150000006f;
f32 g_walkerRotationRamp[3] = { 30.0f, 0.0f, 0.5f };
f32 g_modeWalkerAimShare = 0.5f;
f32 g_modeWalkerSpringRampCurve[4] = { 0.0f, 2.0f, 0.0f, 0.0f };
f32 g_modeWalkerPositionSpring = 6.0f;
f32 g_modeWalkerRotationSpring = 3.0f;
Vec4 g_modeWalkerTintFadeCurve = { 1.0f, 0.0f, -0.75f, 0.0f };
Vec4 g_modeWalkerTintPulseCurve = { 0.699999988f, 0.300000012f, 0.0f, 0.0f };
Vec4 g_modeWalkerLaunchPoint = { -300.0f, 0.0f, 200.0f, 0.0f };
f32 g_modeWalkerLaunchApexHeight = 150.0f;
f32 g_walkerAimRateRamp[3] = { 20.0f, 0.0f, 0.100000001f };
f32 g_walkerAimRateScale = 1.5f;
f32 g_walkerAimDistanceRamp[4] = { 5000.0f, 500.0f, 0.150000006f, 0.0f };
f32 g_walkerAlphaRamp[3] = { 5.0f, 0.0f, 0.100000001f };
f32 g_walkerSpinRate = 3.0f;
f32 g_walkerQuadTexCoords[10] = { 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
f32 g_walkerQuadCorners[16] = { 24.0f, -24.0f, 0.0f, 0.0f, 24.0f, 24.0f, 0.0f, 0.0f, -24.0f, -24.0f, 0.0f, 0.0f, -24.0f, 24.0f, 0.0f, 0.0f };

// Registers the object and appends it to the world's list at 0x1C9C.
void RegisterListedKeepObject(ListedKeepObject* self)
{
    RegisterObject(self);
    AppendToList(&self->world->listedKeepObjects, self);
}

// Unregisters the object and removes it from the world's list at 0x1C9C.
void UnregisterListedKeepObject(ListedKeepObject* self)
{
    UnregisterObject(self);
    RemoveFromList(&self->world->listedKeepObjects, self);
}

// Copies the object's data from src but keeps its own list link.
void CopyListedKeepObject(ListedKeepObject* self, ListedKeepObject* src)
{
    PathCurveObjectLink saved = self->link;
    CopyObjectData(self, src);
    self->link = saved;
}

// Initialises the path follower and sets the pulse start time to -10 s (long ago).
void InitModeWalkerObject(ModeWalker* self)
{
    InitPathFollower(self);
    self->pulseStartTime = -10.0f;
}

// Start of a mode walker: starts the path follower, resolves its links, creates its state walker,
// adds a matrix attachment to its object, expresses the object's position in its parent frame,
// enters mode 1, and sets up the spinning sprite element's icon (animation 0x36A) with zero alpha.
void StartModeWalkerObject(ModeWalker* self)
{
    StartPathFollower(self);
    ResolveObjectLinks(self, 0xA, g_modeWalkerLinks);
    self->stateWalker = (StateWalker*)CreateStateWalker((StateGraph*)self->stateGraph, self, -1, 0);
    AddMatrixAttachment(self->followPart, 5, (Attachment**)&self->followAttachment);
    self->followAttachment->positionMode = 9;
    self->followAttachment->rotationMode = 9;
    self->followPart->desc02()->chooseActiveAttachments(self->followPart);
    TransformPointBetweenFrames(0, self->aimPart, &self->followPart->worldPos, &self->followOffset);
    SetModeWalkerMode(self, 1);
    self->paceChangeTime = 3.4028234663852886e+38f;
    AimReticle* base = &g_spinningSpriteElement;
    ((F32P*)&base->alphaScale)->v = 0.0f;
    base->icon = FindAnimRecord(0x36A);
}

// Per-frame control of the mode walker: in mode 1 a held button (pad bit 0x80) sends its state
// walker to key 0x360, and back to 0x35F on release; in mode 2 a press (bit 0x40) in the armed
// window ends the hit early. While on key 0x35F or 0x360 it steers the aim reticle and turns its
// parts toward it.
// The rotation's weight is a Scalar passed straight to MulX (its expand-time slot, a scalar's
// memory, stored after the product as retail's is), and m2 and the axis are declared after
// that statement: the slot is freed there and the axis takes it (retail's 0x50, between d and m2).
void ControlModeWalker(ModeWalker* self, PadStick* pad, f32 dt)
{
    s32 cur;
    s32 target;
    Mat3 m;
    Vec4 pos;
    Vec4 d;
    f32 angle;
    ControlPathFollower(self, (PadRecord*)pad, dt);
    GetStateWalkerCurrentKey(self->stateWalker, &cur);
    GetStateWalkerTargetKey(self->stateWalker, &target);
    // The pad drives the state walker by mode
    switch (self->walkerMode) {
    case 1:
        if ((pad->held & 0x80) != 0) {
            SetStateWalkerTarget(self->stateWalker, 0x360);
        } else {
            SetStateWalkerTarget(self->stateWalker, 0x35F);
        }
        break;
    case 2:
        if (cur == 0x35F) {
            self->desc05()->finishHit(self);
        } else {
            if ((pad->pressed & 0x40) != 0) {
                ClearPadPressedBits((PadRecord*)pad, 0x40);
                self->buttonPressTime = g_gameTime;
            }
            if (self->pressArmed != 0 && g_gameTime - self->buttonPressTime < g_walkerButtonPressWindow) {
                self->desc05()->finishHit(self);
                TeleportStateWalker(self->stateWalker, 0x35F);
                GetStateWalkerCurrentKey(self->stateWalker, &cur);
                GetStateWalkerTargetKey(self->stateWalker, &target);
            }
        }
        break;
    }
    if ((u32)(cur - 0x35F) < 2) {
        if (target == -1 || target == 0x35F || target == 0x360) {
            if (self->walkerMode == 2) {
                pad = (PadStick*)&g_blankPadRecord;
            }
            SteerWalkerAimAtNearestTarget(&g_spinningSpriteElement, pad);
            // Turn the side part upright, square to the camera's view
            Vu0::Q(m.r[2]) = Vu0::Q(self->worldRot.r[2]);
            u128 n = Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(m.r[2]), Vu0::Q(*(Vec4*)g_camera->rotation)), *(u128*)&self->worldRot.r[1]);
            Vu0::Q(m.r[1]) = n;
            Vu0::Q(m.r[0]) = Vu0::Cross(n, Vu0::Q(m.r[2]));
            TransformRotationBetweenFrames(0, (PlacedObject*)(self->sidePart->parent), &m, &m);
            ApproachRotationWithRamp(&self->sidePart->rot, &m, (RampProfile*)g_walkerRotationRamp, dt, &m, 0);
            (*(FrameFn**)self->sidePart)[34](self->sidePart, &m);
            // Point the aim part at the reticle's place in the world
            UnprojectCameraPoint(g_camera, (f32*)g_modeWalkerScreenPoint, &pos);
            Vu0::Q(d) = Vu0::Sub(Vu0::Q(pos), Vu0::Q(self->aimPart->worldPos));
            BuildBasisFromXAndZHint(&d, &g_unitZVector, &m);
            TransformRotationBetweenFrames(0, (PlacedObject*)(self->aimPart->parent), &m, &m);
            (*(FrameFn**)self->aimPart)[34](self->aimPart, &m);
            // The follow part takes a share of the aim's turn and of its offset
            u128 v = Vu0::Q(self->followOffset);
            u128 rot = Vu0::RotateUntied(m, v);
            Vu0::Q(d) = Vu0::MulX(Vu0::Sub(rot, v), Vu0::ScalarAt(g_modeWalkerAimShare));
            Mat3 m2;
            Vec4 k;
            TransformDirectionBetweenFrames((PlacedObject*)self->aimPart->parent, (PlacedObject*)self->followPart->parent, &d, &self->followAttachment->pos);
            MultiplyMatrices3x3(&self->aimPart->initialRot, &m, &m2);
            TransformRotationBetweenFrames((PlacedObject*)self->aimPart->parent, (PlacedObject*)self->followPart->parent, &m2, &m2);
            MatrixToAxisAngle(&m2, &angle, &k);
            BuildAxisAngleMatrix(&k, g_modeWalkerAimShare * angle, &self->followAttachment->rot);
            ClearRootTries(self);
        }
    }
}

// Per-frame update of the mode walker: updates it as a path follower, then for each contact with a
// part of mode 1 or 4 offers that part's owner chain a contact message (slot 71, prepareHit) until one of
// them handles it.
void UpdateModeWalkerObject(ModeWalker* self, f32 dt)
{
    s32 buf[4];
    UpdatePathFollower(self, dt);
    if (self->contactChainHead != 0) {
        BodyContact* n = (BodyContact*)self->contactChainHead;
        do {
            s32 j = (n->end[0].body != self);
            Collider* c = n->end[1 - j].part;
            while (c != 0 && c->partMode == 0) c = (Collider*)c->parent;
            if (c != 0 && (c->partMode == 1 || c->partMode == 4)) {
                InitHitRequest((HitRequest*)buf, HIT_KIND_KNOCKBACK, c);
                while (c != 0) {
                    if (((s32 (*)(Collider*, BodyContact*, void*))c->desc03()->prepareHit)(c, n, buf) != 0) break;
                    c = (Collider*)c->parent;
                }
                ((SwitchedColliderDescriptor*)self->desc)->applyHit(self, buf);
            }
            n = n->next;
        } while (n != 0);
        FreePooledContactChain((World*)self->world, (BodyContact*)self->contactChainHead);
        self->contactChainHead = 0;
    }
    // The follow part's springs ramp up along a curve of the time since the pulse began
    f32 t = g_gameClock.time - self->pulseStartTime;
    f32 v = g_modeWalkerSpringRampCurve[0] + t * (g_modeWalkerSpringRampCurve[1] + t * g_modeWalkerSpringRampCurve[2]);
    ValueRange* r = &g_unitRange;
    f32 lo = g_unitRange.lo;
    f32 hi = r->hi;
    f32 x;
    if (v < lo) x = lo;
    else if (hi < v) x = hi;
    else x = v;
    SetScaledPositionSpring(self->followPart, x * g_modeWalkerPositionSpring);
    SetScaledRotationSpring(self->followPart, x * g_modeWalkerRotationSpring);
    if (self->pulseActive != 0 && self->walkerMode != 2 && g_gameClock.time - self->pulseFadeStart > 2.0f) self->pulseActive = 0;
}

// A matrix set from three rows passed by reference as the signed 128-bit type: the unsigned rows
// the caller passes are each copied to a temporary of their own, a scalar's memory, which retail's
// frame keeps after the matrix locals (docs/TOOLCHAIN.md, "Rows bound by reference as s128").
static inline void SetMatrixRows(Mat3& m, const s128& a, const s128& b, const s128& c)
{
    Vu0::Q(m.r[0]) = (u128)a;
    Vu0::Q(m.r[1]) = (u128)b;
    Vu0::Q(m.r[2]) = (u128)c;
}

// Recomputes the walker's frame after it moved: updates the path follower frame and, when it has a
// path and a parent object, turns its rotation by the parent's and by a basis built from the path
// direction at the walker's time.
void RecomputeModeWalker(ModeWalker* self)
{
    RecomputePathFollowerFrame(self);
    if (self->path != 0 && self->pathFrameObject != 0) {
        Vec4 pos;
        Vec4 dir;
        Mat3 m1;
        Mat3 m2;
        PathCurve* curve = self->path->curve;
        void (*fn)(PathCurve*, f32, Vec4*, Vec4*) = curve->vt->sampleAtTime;
        if (fn) {
            fn(curve, self->pathTime, &pos, &dir);
        }
        MultiplyMatrices3x3(&self->initialRot, &self->pathFrameObject->initialRot, &m1);
        BuildBasisFromXAndZHint(&dir, &g_unitZVector, &m2);
        u128 r0 = Vu0::Q(m1.r[0]);
        u128 r1 = Vu0::Q(m1.r[1]);
        u128 r2 = Vu0::Q(m1.r[2]);
        u128 x = Vu0::RotateRows(r0, r1, r2, Vu0::Q(m2.r[0]));
        u128 y = Vu0::RotateRows(r0, r1, r2, Vu0::Q(m2.r[1]));
        u128 z = Vu0::RotateRows(r0, r1, r2, Vu0::Q(m2.r[2]));
        Mat3 rot;
        SetMatrixRows(rot, x, y, z);
        m2 = rot;
        self->pathFrameObject->desc02()->setPosition(self->pathFrameObject, &pos);
        self->pathFrameObject->desc02()->setRotation(self->pathFrameObject, &m2);
    }
}

// Activates the path follower, then switches the spinning sprite element to its active look and
// aims it at (0, 0, 2000); on deactivation it resets the element and clears the pulse flag.
void HandleModeWalkerActivation(ModeWalker* self, void* active)
{
    HandlePathFollowerActivation(self, active);
    if (active) {
        AimReticle* e = &g_spinningSpriteElement;
        e->vt->setMode(e, 2);
        Vu0::Q(e->aim) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
    } else {
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, 0);
        self->pulseActive = 0;
    }
}

// Draw hook that tints the walker while its pulse is active: the colour is blended from the base
// 0x800000A0 by a polynomial in a fade value (which grows over 2 s once the mode has changed) and
// in the cosine of the time since the pulse began (10 radians per second).
void ApplyModeWalkerTint(ModeWalker* o, void* a, void* b)
{
    Rgba4 c;
    u8 from[4];
    *(u32*)from = 0x800000A0;
    if (o->pulseActive) {
        f32 t;
        if (o->walkerMode != 2) {
            t = (g_gameClock.time - o->pulseFadeStart) * 0.5f;
        } else {
            t = 0.0f;
        }
        f32 s = Cosine((g_gameClock.time - o->pulseStartTime) * 10.0f);
        f32 p = g_modeWalkerTintFadeCurve.x + t * (g_modeWalkerTintFadeCurve.y + t * g_modeWalkerTintFadeCurve.z);
        f32 x = ClampHelper::Of(p, g_unitRange.lo, g_unitRange.hi);
        f32 q = g_modeWalkerTintPulseCurve.x + s * (g_modeWalkerTintPulseCurve.y + s * g_modeWalkerTintPulseCurve.z);
        f32 y = ClampHelper::Of(q, g_unitRange.lo, g_unitRange.hi);
        f32 w = x * y;
        f32 u = 1.0f - w;
        c.r = (u8)(u * g_defaultModelColor.r + w * from[0]);
        c.g = (u8)(u * g_defaultModelColor.g + w * from[1]);
        c.b = (u8)(u * g_defaultModelColor.b + w * from[2]);
        c.a = g_defaultModelColor.a;
    } else {
        c = g_defaultModelColor.color;
    }
    SetObjectTreeRecordValue(o, *(u32*)&c);
    ApplyPlacedObjectTransform(o, (Camera*)a, (ScaledTransform*)b);
}

// Captures the path follower's pose into outv and stores the owner's worldPos of
// aimPart after it, as the pose's position (offset 0x10).
void CaptureModeWalkerTarget(ModeWalker* self, void* outv)
{
    Vec4* out = &((ColliderPose*)outv)->position;
    CapturePathFollowerPose((PathFollower*)self, (ColliderPose*)outv);
    *out = self->aimPart->worldPos;
}

// Gives 1 (blocked) unless the walker is in mode 1 with no pulse running and the pad select flag
// not held.
s32 IsModeWalkerImmuneToHit(ModeWalker* self)
{
    if (self->walkerMode != 1 || self->pulseActive != 0 || IsPadSelectFlagHeld(self->world) != 0) return 1;
    return 0;
}

// Gives whether a pulse is running, which is how the walker shows it took the request.
s32 HasModeWalkerAcceptedRequest(ModeWalker* p) { return p->pulseActive != 0; }

// Finishes the switched collider and puts the walker back into mode 1.
void FinishModeWalker(ModeWalker* self)
{
    FinishSwitchedCollider(self);
    SetModeWalkerMode(self, 1);
}

// Throws the player from the walker's frame: works out a jump velocity from a fixed point
// and gives it to the player, turns the player's heading to face against that velocity, and sets
// the player to state 4 with argument 0x2B.
void LaunchPlayerFromModeWalker(void* walker, void* playerObject)
{
    Player* player = (Player*)playerObject;
    Vec4 launchPoint;
    Vec4 velocity;

    TransformPointBetweenFrames((PlacedObject*)walker, 0, &g_modeWalkerLaunchPoint, &launchPoint);
    ComputeColliderJumpVelocity(player, (f32*)&launchPoint, (f32*)&velocity, g_modeWalkerLaunchApexHeight);
    player->desc02()->setVelocity(player, &velocity);
    f32 r = ArctangentOfRatio(velocity.y, velocity.x);
    player->heading = WrapAngle(r + 3.1415927f);
    TurnColliderTowardHeading(player);
    SetPlayerState(player, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
}

// The walker is hit (slot 76): refused when its slot 75 says so; starts the colour pulse while
// Sly has a lucky charm (HasLuckyCharm) and records the time. Without a charm it hands the player a
// knockback whose callback launches him from the walker; then it tells its listeners of the hit.
s32 ApplyHitToModeWalker(ModeWalker* self, HitRequest* request)
{
    HitRequestOrNotice loc;
    s32 r;
    Player* player;
    Player* receiver;

    if (self->desc05()->isImmuneToHit(self, request->kind)) {
        return 0;
    }
    // A lucky charm takes the hit: the walker pulses and only drops to mode 2 (as it does with
    // no player)
    if (HasLuckyCharm()) {
        self->pulseActive = 1;
    }
    self->pulseStartTime = g_gameTime;
    r = HasLuckyCharm();
    if (r == 0) {
        player = g_player;
        if (player != 0) {
            goto then_block;
        }
    }
    SetModeWalkerMode(self, 2);
    goto tail;
then_block:
    // Without one the player falls off the walker and is knocked back, launched from its frame
    g_player->desc->addToParent(g_player);
    g_player->desc02()->copyFrameFrom(g_player, (PlacedObject*)self->playerFrameObject);
    ((BaseObject*)self->playerFrameObject)->desc->removeFromParent((BaseObject*)self->playerFrameObject);
    SetSwitchedColliderEnabled((SwitchedCollider*)g_player, 1);
    SetPlayerState(g_player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
    ActivateSwitchedCollider((void*)g_player);
    SetModeWalkerMode(self, 3);
    InitHitRequest(&loc.request, HIT_KIND_KNOCKBACK, self);
    receiver = g_player;
    receiver = g_player;
    loc.request.onHit = (void (*)(void*, void*))LaunchPlayerFromModeWalker;
    (void)receiver->desc05()->applyHit(receiver, &loc.request);
tail:
    // Tell the listeners of the hit
    loc.notice.receiver = self;
    loc.notice.source = request->source;
    self->desc->sendNotification(self, 0x17, &loc.notice);
    return 1;
}

// On notification 0x13 from the state walker's player, sets fC00 to 1 for message 0x15E and to 0
// for 0x15F; then passes everything on to the path follower's handler.
void HandleModeWalkerNotification(ModeWalker* self, s32 code, MessageBody* rec)
{
    if (code == 0x13) {
        StateWalker* sub = self->stateWalker;
        s32 key = rec->sourceId;
        if (sub != 0 && key == (s32)sub->player) {
            s32 kind = rec->code;
            if (kind != 0x15E) {
                if (kind == 0x15F) {
                    self->pressArmed = 0;
                }
            } else {
                self->pressArmed = 1;
            }
        }
    }
    HandlePathFollowerNotification(self, code, (CountedNotice*)rec);
}

// Extracts the contacts by part mode into the contact list at offset 0xC04.
void ExtractModeWalkerContacts(ModeWalker* self)
{
    ExtractContactsByPartMode(self, (BodyContact**)&self->contactChainHead);
}

// Changes the walker's mode (0 to 4): leaving mode 2 or 3 records the time of the change for the
// tint, then each new mode sets the state walker's target (0x35E for mode 0 and so on) and the
// follower's behaviour.
void SetModeWalkerMode(ModeWalker* self, s32 mode)
{
    s32 old;

    if (mode == self->walkerMode) {
        return;
    }
    old = self->walkerMode;
    if (old < 4) {
        if (old >= 2) {
            self->pulseFadeStart = g_gameClock.time;
        }
    }
    switch (mode) {
    case 0:
        SetStateWalkerTarget(self->stateWalker, 0x35E);
        break;
    case 1:
        SetStateWalkerTarget(self->stateWalker, 0x35F);
        break;
    case 2:
        TeleportStateWalker(self->stateWalker, 0x361);
        self->pulseFadeStart = 3.40282347e+38f;
        break;
    case 3:
        TeleportStateWalker(self->stateWalker, 0x362);
        self->pulseFadeStart = 3.40282347e+38f;
        break;
    }
    // The pickup reach is on in modes 1 and 4, off in 0, 2 and 3
    if (mode == 0) {
        self->data.pickupReachActive = 0;
    } else if (mode < 0) {
        self->data.pickupReachActive = 1;
    } else if (mode >= 4) {
        self->data.pickupReachActive = 1;
    } else if (mode >= 2) {
        self->data.pickupReachActive = 0;
    } else {
        self->data.pickupReachActive = 1;
    }
    self->walkerMode = mode;
    self->walkerModeTime = g_gameClock.time;
}

// Moves the element's aim point toward the nearest candidate: each object of the class 75 list that
// is in front of the camera (depth at least 100) is projected to the screen, scored by its distance
// from the current aim point scaled by its apparent size, and the best one is chosen; the pad stick
// input is then applied around it.
void SteerWalkerAimAtNearestTarget(AimReticle* self, PadStick* pad)
{
    Vec4 p;
    Vec4 best;
    f32 bestScore = 3.40282347e+38f;
    Vu0::Q(best) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
    AimSpot* chosen = 0;
    // The aim spot in front of the camera nearest the reticle (the current one counts half)
    for (AimSpot* o = (AimSpot*)g_aimSpotList.list.head; o != 0; o = *(AimSpot**)&o->link) {
        GetObjectWorldPosition(o, &p);
        ProjectPointToCamera(g_camera, &p, (f32*)&p);
        if (p.z < 100.0f) {
            continue;
        }
        f32 r = o->radius / (p.z * g_camera->projectionScaleX);
        u128 d = Vu0::Sub(Vu0::Q(p), Vu0::Q(self->aim));
        f32 eps = 0.0001f;
        f32 score = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(d, d))) - r;
        score = eps >? score;
        if (o == self->target) {
            score *= 0.5f;
        }
        if (score < bestScore || (score == bestScore && p.z < best.z)) {
            Vu0::Q(best) = Vu0::Q(p);
            bestScore = score;
            chosen = o;
        }
    }
    // The stick moves the reticle at eased rates (Y inverted by the option); its depth eases
    // to the chosen spot's, at least 1000
    self->rateX = ApproachValueWithRamp(self->rateX, pad->x, g_gameClock.dt, (RampProfile*)g_walkerAimRateRamp, 0);
    f32 y = pad->y;
    if (g_saveData->optionFlags & 0x400) {
        y = -y;
    }
    self->rateY = ApproachValueWithRamp(self->rateY, y, g_gameClock.dt, (RampProfile*)g_walkerAimRateRamp, 0);
    self->aim[0] = ClampHelper::Of(self->aim[0] + g_gameClock.dt * self->rateX * g_walkerAimRateScale, -1.0f, 1.0f);
    self->aim[1] = ClampHelper::Of(self->aim[1] - g_gameClock.dt * self->rateY * g_walkerAimRateScale, -1.0f, 1.0f);
    f32 far = 1000.0f;
    self->aim[2] = ApproachValueWithRamp(self->aim[2], far >? best.z, g_gameClock.dt, (RampProfile*)g_walkerAimDistanceRamp, 0);
    self->target = chosen;
}

// Draws the spinning sprite element (an icon): its alpha fades toward 1 while menus and fades are
// clear and toward 0 otherwise (snapping at once when the camera snaps), and when visible it draws
// the icon turned by the element's angle.
void DrawSpinningSpriteElement(AimReticle* self)
{
    Rgba4 col;
    Mat3 m;
    Vec4 p;
    if (self->icon == 0) {
        return;
    }
    // Fade in and out with the menus
    f32 target = AreMenusAndFadeClear() != 0 ? 1.0f : 0.0f;
    if (g_camera->snapping != 0) {
        self->alphaScale = target;
    } else {
        self->alphaScale = ApproachValueWithRamp(self->alphaScale, target, g_frameStep, (RampProfile*)g_walkerAlphaRamp, 0);
    }
    if (self->alphaScale == 0.0f) {
        return;
    }
    // packet data: skips the GIF tag quadword, not an object field
    AppendPacketQuadwords(&g_gsPacketWriter, ((SpriteIcon*)self->icon)->packets->count - 1, ((SpriteIcon*)self->icon)->packets->data + 0x10);
    // The icon's quad, spun by the clock, at the reticle's point on screen
    BeginGifTag(&g_gsPacketWriter, 0, 1, 0xE);
    AddGifRegisterWrite(&g_gsPacketWriter, 0x47, 0x30000);
    *(u32*)&col = 0x80FFFFFF;
    BuildAxisAngleMatrix(&g_unitZVector, g_gameTime * g_walkerSpinRate, &m);
    BeginGifTag(&g_gsPacketWriter, 0x5C, 3, 0x412);
    col.a = (u8)(s32)(self->alphaScale * (f32)col.a);
    for (u32 i = 0; i < 4; i++) {
        f32 sx = self->aim[0] * 320.0f + 320.0f;
        f32 sy = self->aim[1] * -246.400009f + 246.400009f;
        Vu0::Q(p) = Vu0::Rotate(m, Vu0::Q(g_walkerQuadCorners[i * 4]));
        p.x = p.x + sx;
        p.y = p.y + sy;
        AddGifStEntry(&g_gsPacketWriter, g_walkerQuadTexCoords[i * 2], g_walkerQuadTexCoords[i * 2 + 1], 1.0f);
        AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)&col);
        f32 left = 1728.0f;
        s32 px = (s32)((p.x + left) * 16.0f);
        s32 py = (s32)((p.y * 0.45454547f + 1936.0f) * 16.0f);
        AddGifXyzfEntry(&g_gsPacketWriter, px, py, 0, 0);
    }
}
