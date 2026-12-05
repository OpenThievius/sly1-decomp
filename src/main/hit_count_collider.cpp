// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "assist_controller.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "button_code.h"
#include "pause_menu_page.h"
#include "asm_functions.h"
#include "id_linked_object.h"
#include "asm_func.h"
#include "vu0.h"
#include "base_object.h"
#include "switched_collider.h"
#include "globals.h"
#include "screen_element.h"
#include "attachment.h"
#include "animation.h"
#include "hit_request.h"
#include "pad_record.h"
#include "object_finder.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/effect_spawner.h"
#include "functions/game_progress.h"
#include "functions/matrix.h"
#include "functions/path_follower.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/world.h"
#include "functions/warp_menu.h"
#include "class_id.h"

// The collider's states (SetHitCountColliderState); -1 before the first.
enum HitCountColliderState {
    HIT_COUNT_STATE_NONE = -1,
    HIT_COUNT_STATE_IDLE = 0,       // stateAnims[0]; no code of this file enters it
    HIT_COUNT_STATE_DRIVING = 1,    // the player steers and aims with the sticks
    HIT_COUNT_STATE_SAVED = 2,      // a lucky charm took the hit; finishHit returns to driving
    HIT_COUNT_STATE_FAILED = 3,     // hit with no charm: the fail animation
    HIT_COUNT_STATE_TRY_AGAIN = 4,  // the try-again page over the fail animation's last frame
};

// The hits it shrugs off at the start and after a lucky charm saved it.
#define HIT_COUNT_START_HITS 5
#define HIT_COUNT_REFILL_HITS 3
// The id of the objects it collects (NoteHitCountColliderContact), and the class of the group
// object a collected one's group answers to (derived from the transform object).
#define HIT_COUNT_COLLECTIBLE_ID 0x52F
#define HIT_COUNT_COLLECT_GROUP_CLASS 0x77
// The keys of the state walker while the right stick aims and while it does not [inference: its
// firing and idle states].
#define HIT_COUNT_WALKER_AIMING 0x485
#define HIT_COUNT_WALKER_IDLE 0x484
// The notification it sends itself on a hit (a HitNotice).
#define HIT_COUNT_NOTIFY_HIT 0x17
// How long the accepted mark lasts once the saved state ends, in seconds.
#define HIT_COUNT_MARK_DURATION 2.0f
// The tint (an RGBA word): green, and the red the accepted mark pulses toward.
#define HIT_COUNT_TINT_NORMAL 0x8010FF00
#define HIT_COUNT_TINT_ALERT 0x800000FF
// The largest float: a time never reached, a distance beyond any.
#define HIT_COUNT_FLT_MAX 3.4028235e+38f

// A quadratic in t (c[0] + t * (c[1] + t * c[2])), on 16 bytes: the file's four start on a
// 16-byte line, so 0x274A48 is padding after the float before the first.
struct __attribute__((aligned(16))) PaddedQuadratic { f32 c[3]; };

extern f32 g_stepScale;
// g_hitCountCaptionB's shown word, under its own label: retail reaches it by that label (PAL's
// caption is longer, so g_hitCountCaptionB.shown would be another address there).
extern s32 g_hitCountCaptionBShown;

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
extern "C" f32 Cosine(f32 x);
void SetPauseMenuLayerPage(PauseMenu* a, s32 b, s32 c);
void SetHitCountColliderState(HitCountCollider* self, s32 state);
void SendHitCountColliderRequest(HitCountCollider* self, BaseObject* requester);

// The file's .data, in retail's order.
s32 g_hitCountColliderLinks[36] = { 4, 1317, 1632, 4, 1320, 1580, 2, 354, 1420, 2, 355, 1424, 6, 352, 1412, 0, 1319, 1636, 0, 1321, 1560, 0, 1322, 1564, 0, 1323, 1568, 0, 1324, 1572, 0, 1325, 1652, 0, 1326, 1656 };
s32 g_hitCountCollectTotal = 13;
f32 g_hitCountHitRadius = 150.0f;
PaddedQuadratic D_00274A50 = { { 0.2f, 0.0f, 0.0f } };
f32 g_hitCountRotationRamp[3] = { 40.0f, 0.0f, 0.3f };
PaddedQuadratic D_00274A70 = { { 1.0f, 0.0f, -0.75f } };
PaddedQuadratic D_00274A80 = { { 0.7f, 0.3f, 0.0f } };
f32 g_hitCountStickSpeedScale[2] = { 1200.0f, 1.0f };
f32 g_hitCountMinSpeedLimit = 0.25f;
f32 g_hitCountAccelLimit = 3000.0f;
f32 D_00274AA0 = 0.1f;
f32 g_hitCountTurnRamp[3] = { 20.0f, 0.0f, 0.3f };
f32 g_hitCountPushSpeed = 1000.0f;
f32 g_hitCountItemSpeedRange[2] = { 0.0f, 300.0f };
PaddedQuadratic g_hitCountItemSpinRange = { { -1.0f, 1.0f, 0.0f } };

// Initialises a hit-count collider: the switched collider's defaults, no state yet and the
// starting hits.
void InitHitCountCollider(HitCountCollider* self)
{
    InitSwitchedCollider(self);
    self->state = HIT_COUNT_STATE_NONE;
    self->hitsLeft = HIT_COUNT_START_HITS;
}

// Two floats (+0x2DC, +0x2E0 of f62C) copied as one unaligned doubleword, and a pointer stored
// unaligned into a screen element.
struct __attribute__((packed)) UnalignedFloatPair { u64 v; };
struct __attribute__((packed)) UnalignedPointer { void* p; };

// Start of the collider: starts the placed object, keeps its radius as the base radius, resolves
// its links, creates the state walker, and records its heading and its aim object's heading and
// the driven object's base values; it points the two counter captions at its collected count (out
// of g_hitCountCollectTotal) and its hits left, becomes the world's active follower, counts itself
// among its items and starts driving.
void StartHitCountCollider(HitCountCollider* self)
{
    StartPlacedObject(self);
    self->baseRadius = self->sphereRadius;
    ResolveObjectLinks(self, sizeof(g_hitCountColliderLinks) / sizeof(g_hitCountColliderLinks[0]) / 3, (ObjectLink*)g_hitCountColliderLinks);
    self->walker = CreateStateWalker((StateGraph*)self->walkerGraph, self, -1, 0);
    self->heading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    PlacedObject* aim = self->aimObject;
    self->aimHeading = ArctangentOfRatio(aim->rot.r[0].y, aim->rot.r[0].x);
    *(UnalignedFloatPair*)&self->drivenBaseX = *(UnalignedFloatPair*)&((IdLinkedObject*)self->drivenObject)->f2DC;
    CounterCaption* collectedCaption = &g_hitCountCaptionA;
    ((UnalignedPointer*)&collectedCaption->target)->p = (u8*)&self->collectedCount;
    CounterCaption* hitsCaption = &g_hitCountCaptionB;
    ((UnalignedPointer*)&hitsCaption->target)->p = (u8*)&self->hitsLeft;
    collectedCaption->limit = &g_hitCountCollectTotal;
    hitsCaption->rate = 4.0f;
    SetWorldActiveFollower(self->world, self);
    s32 itemCount = self->itemCount;
    self->items[itemCount] = self;
    self->itemCount = itemCount + 1;
    SetHitCountColliderState(self, HIT_COUNT_STATE_DRIVING);
}

// Per-frame update of the hit-count collider (dt the frame time): updates it as a switched
// collider; counts a collected object and is knocked back by one that touched it; plays the hit clip
// (each hit uses one of hitsLeft) and, while it plays, slows the game's step and grows the radius
// toward the hit radius; clears the accepted mark HIT_COUNT_MARK_DURATION after it was set; turns
// the aim object toward the aim heading; tints itself (pulsing toward red while the accepted mark
// lasts) and drives the linked object by the stick.
void UpdateHitCountCollider(HitCountCollider* self, f32 dt)
{
    f32 aimTurn[12];
    f32 aimRotation[12];
    u32 tint[4];
    u32 alertTint[4];
    UpdateSwitchedCollider(self, dt);
    // A collected object is counted, its group object told, and it leaves the world.
    if (self->collectedObject) {
        void* group = FindFirstObjectByIdGathered(self->world, OBJECT_SEARCH_GROUP | OBJECT_SEARCH_UNATTACHED, HIT_COUNT_COLLECT_GROUP_CLASS, self->collectedObject);
        if (group) SendEmptyMessage((MemberObject*)group);
        self->collectedCount = self->collectedCount + 1;
        self->collectedObject->desc->removeFromParent(self->collectedObject);
        self->collectedObject = 0;
    }
    if (self->touchedObject) {
        SendHitCountColliderRequest(self, self->touchedObject);
        self->touchedObject = 0;
    }
    // The hit clip: started by a pending hit (one of hitsLeft), stopped once it has run out.
    if (self->hitPlayer) {
        if (self->hitPlayer->speed == 0.0f) {
            StopAnimationPlayer(self->hitPlayer);
            self->hitPlayer = 0;
        }
    } else if (self->hitPending) {
        CreateAnimationPlayerWithoutPresetTargets((Animation*)self->hitClip, self, 0.0f, 1.0f, 0, &self->hitPlayer);
        self->hitsLeft = self->hitsLeft - 1;
        g_hitCountCaptionBShown = -1; // redraw the hits caption at once
    }
    self->hitPending = 0;
    // While it plays, the step scale follows a curve of its progress (clamped to 0..1) and the
    // radius grows toward the hit radius.
    f32 progress;
    if (self->hitPlayer) {
        f32* limits = &g_unitRange.lo;
        f32 clipProgress = self->hitPlayer->time / self->hitPlayer->anim->length;
        f32* curve = D_00274A50.c;
        f32 lo = limits[0];
        f32 hi = limits[1];
        f32 stepScale = curve[0] + clipProgress * (curve[1] + clipProgress * curve[2]);
        if (stepScale < lo) stepScale = lo;
        else if (hi < stepScale) stepScale = hi;
        g_stepScale = stepScale;
        progress = clipProgress;
    } else {
        g_stepScale = 1.0f;
        progress = 0.0f;
    }
    f32 radius = progress * g_hitCountHitRadius + (1.0f - progress) * self->baseRadius;
    self->outerRadius = radius;
    self->sphereRadius = radius;
    if (self->acceptedMark) {
        if (g_gameClock.time - self->markStartTime > HIT_COUNT_MARK_DURATION) self->acceptedMark = 0;
    }
    // Turn the aim object toward the aim heading.
    f32 heading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    BuildAxisAngleMatrix((const Vec4*)&g_unitZVector, self->aimHeading - heading, (Mat3*)aimTurn);
    ApproachRotationWithRamp(&self->aimObject->rot, (Mat3*)aimTurn, (RampProfile*)g_hitCountRotationRamp, dt, (Mat3*)aimRotation, 0);
    self->aimObject->desc02()->setRotation(self->aimObject, (Mat3*)aimRotation);
    // The tint: green, pulsing toward red while the accepted mark lasts, the pulse fading as the
    // state goes on (held at full in the saved state).
    tint[0] = HIT_COUNT_TINT_NORMAL;
    alertTint[0] = HIT_COUNT_TINT_ALERT;
    if (self->acceptedMark) {
        f32 stateAge;
        if (self->state != HIT_COUNT_STATE_SAVED) stateAge = (g_gameClock.time - self->stateTime) * 0.5f;
        else stateAge = 0.0f;
        f32 pulse = Cosine((g_gameClock.time - self->acceptedTime) * 10.0f);
        f32 fadeCurve = D_00274A70.c[0] + stateAge * (D_00274A70.c[1] + stateAge * D_00274A70.c[2]);
        f32 lo = g_unitRange.lo;
        f32 hi = g_unitRange.hi;
        f32 fade = fadeCurve < lo ? lo : (hi < fadeCurve ? hi : fadeCurve);
        f32 pulseLevel = D_00274A80.c[0] + pulse * (D_00274A80.c[1] + pulse * D_00274A80.c[2]);
        f32 lo2 = g_unitRange.lo;
        f32 hi2 = g_unitRange.hi;
        if (pulseLevel < lo2) pulseLevel = lo2;
        else if (hi2 < pulseLevel) pulseLevel = hi2;
        // Mix the two colours by the faded pulse. (Each channel written out, stored red, blue,
        // green: a loop over the channels, or a helper clamping to g_unitRange above, changes the
        // code.)
        f32 alert = fade * pulseLevel;
        f32 normal = 1.0f - alert;
        f32 red = normal * ((u8*)tint)[0] + alert * ((u8*)alertTint)[0];
        f32 green = normal * ((u8*)tint)[1] + alert * ((u8*)alertTint)[1];
        f32 blue = normal * ((u8*)tint)[2] + alert * ((u8*)alertTint)[2];
        ((u8*)tint)[0] = (s32)red;
        ((u8*)tint)[2] = (s32)blue;
        ((u8*)tint)[1] = (s32)green;
    }
    SetObjectTreeRecordValue(self, tint[0]);
    // Drive the linked object by the stick.
    ((IdLinkedObject*)self->drivenObject)->f2DC = self->stickGain * self->drivenBaseX;
    ((IdLinkedObject*)self->drivenObject)->f2E0 = self->stickGain * self->drivenBaseY;
    ((IdLinkedObject*)self->drivenObject)->linkId = 0;
}

// Shows the two counter captions while the menus and fade are clear and hides them otherwise.
void ShowHitCountColliderCounters()
{
    if (AreMenusAndFadeClear()) {
        g_hitCountCaptionA.vt->show(&g_hitCountCaptionA);
        g_hitCountCaptionB.vt->show(&g_hitCountCaptionB);
    } else {
        g_hitCountCaptionA.vt->hide(&g_hitCountCaptionA);
        g_hitCountCaptionB.vt->hide(&g_hitCountCaptionB);
    }
}

// Per-frame control while the player drives the collider (pad the frame's pad record): once the
// state's clip has run out, a saved state ends (finishHit, slot 80) and a failed one shows the
// try-again page; outside the driving state it stands still, while driving the left stick steers
// and sets the speed and the right stick aims.
void ControlHitCountCollider(HitCountCollider* self, PadRecord* pad, f32 dt)
{
    AnimationPlayer* stateClip = self->animPlayer;
    if (stateClip != 0 && stateClip->speed == 0.0f) {
        switch (self->state) {
        case HIT_COUNT_STATE_SAVED:
            self->desc05()->finishHit(self);
            break;
        case HIT_COUNT_STATE_FAILED:
            SetHitCountColliderState(self, HIT_COUNT_STATE_TRY_AGAIN);
            break;
        }
    }
    if (self->state != HIT_COUNT_STATE_DRIVING) {
        self->speedLimit = g_hitCountMinSpeedLimit;
        self->desiredVelocity = g_zeroVector;
    } else {
        // The left stick: the heading (camera-relative), the speed and the driven object's gain.
        if (0.0f < pad->stickMagnitude) {
            ComputeCameraRelativeStickHeading(g_camera, pad, 0, &self->heading);
        }
        f32 speedScale = g_hitCountStickSpeedScale[0];
        f32 speedLimit = g_hitCountMinSpeedLimit;
        speedLimit = speedLimit >? pad->stickMagnitude;
        self->speedLimit = speedLimit;
        ComputePolarOffset((Vec3*)&self->desiredVelocity, self->heading, speedScale * pad->stickMagnitude, 0.0f);
        self->stickGain = (D_00274AA0 >? pad->stickMagnitude);
        // The right stick: the aim heading, and the walker's aiming key while it is pushed.
        if (0.0f < pad->secondStickMagnitude) {
            ComputeCameraRelativeStickHeading(g_camera, pad, 1, &self->aimHeading);
            if (self->walker != 0) {
                SetStateWalkerTarget((StateWalker*)self->walker, HIT_COUNT_WALKER_AIMING);
            }
        } else if (self->walker != 0) {
            SetStateWalkerTarget((StateWalker*)self->walker, HIT_COUNT_WALKER_IDLE);
        }
    }
    HandleStepSequenceSkipButtons(self, pad);
    ClearRootTries(self);
}

// Per-frame step: steps the collider, turns it toward its heading (yaw only) with the turn ramp,
// and applies a force that pulls its velocity toward the desired velocity, limited to a maximum
// acceleration, divided by dt.
void StepHitCountCollider(HitCountCollider* self, f32 dt)
{
    Mat3 facing;
    Vec4 accel;
    Vec4 dtVector;
    StepCollider(self, dt);
    BuildYawPitchMatrix(self->heading, 0.0f, &facing);
    TurnColliderTowardRotation(self, dt, &facing, g_hitCountTurnRamp);
    Vu0::Q(accel) = Vu0::Sub(Vu0::Q(self->desiredVelocity), Vu0::Q(self->velocity));
    ClampVectorLength(&accel, &accel, g_hitCountAccelLimit * self->speedLimit * dt);
    Vu0::Q(dtVector) = Vu0::FromFloat(dt);
    Vu0::Q(accel) = Vu0::DivX(Vu0::Q(accel), Vu0::Q(dtVector));
    AddColliderForce(self, &accel);
}

// Contact method: notes what touched the collider (the other end of the contact, the collider at
// end): a player-flagged collider is a hit, taken by one of hitsLeft (hitPending) or, with none
// left and no hit clip playing, kept as touchedObject (a knockback, UpdateHitCountCollider);
// a collectible is kept as collectedObject.
void NoteHitCountColliderContact(HitCountCollider* self, BodyContact* contact, s32 end)
{
    ContactEnd* other = &contact->end[1 - end];
    if (IsObjectOfKind(other->body, CLASS_PLAYER_FLAGGED_COLLIDER)) {
        if (self->hitsLeft > 0) {
            self->hitPending = 1;
            return;
        }
        if (self->hitPlayer == 0) self->touchedObject = other->body;
        return;
    }
    if (MatchesObjectId(other->body, HIT_COUNT_COLLECTIBLE_ID)) self->collectedObject = other->body;
}

// Contact method: while the hit clip plays and the radius grows, the contact point at end moves
// outward from the centre at the growth speed, added to its velocity.
// The velocity is read first, and each of the three references to the end takes its address
// again through Q (docs/toolchain/reloads-and-stores.md, "Three adds of one address").
void ResolveHitCountColliderContact(HitCountCollider* self, BodyContact* contact, s32 end)
{
    AnimationPlayer* hitPlayer = self->hitPlayer;
    if (hitPlayer != 0) {
        u128 velocity = Vu0::Q(contact->end[end].velocity);
        u128 growthSpeed = Vu0::Scalar((g_hitCountHitRadius - self->baseRadius) / hitPlayer->anim->length);
        u128 outward = Vu0::Sub(Vu0::Q(contact->end[end].point), Vu0::Q(self->worldPos));
        Vu0::Q(contact->end[end].velocity) = Vu0::MulAddX(velocity, Vu0::DivX(outward, Vu0::Length(outward)), growthSpeed);
    }
}

// A request is blocked while BUTTON_CODE_FLAG_BLOCK_REQUESTS is set or the pad-select flag is held.
s32 IsHitCountColliderImmuneToHit(HitCountCollider* self)
{
    if ((g_buttonCodeFlags & BUTTON_CODE_FLAG_BLOCK_REQUESTS) || IsPadSelectFlagHeld(self->world)) return 1;
    return 0;
}

// Takes a hit (slot applyHit): refused when isImmuneToHit (slot 75) says so; a knockback request
// gets its reply (the push away). While a hit is already being played out (saved, failed or try
// again) or the accepted mark lasts, the hit is only reported taken; otherwise a lucky charm saves
// the collider (the saved state and the accepted mark), or it fails, and it notifies itself.
s32 ApplyHitToHitCountCollider(HitCountCollider* self, HitRequest* request)
{
    HitNotice notice;
    s32 state;
    if (self->desc05()->isImmuneToHit(self, request->kind)) return 0;
    if (request->kind == HIT_KIND_KNOCKBACK) {
        if (request->onHit != 0) request->onHit(request->context, self);
    }
    state = self->state;
    if (state <= HIT_COUNT_STATE_TRY_AGAIN) {
        if (state >= HIT_COUNT_STATE_SAVED) return 1;
    }
    if (self->acceptedMark != 0) return 1;
    if (HasLuckyCharm()) {
        SetHitCountColliderState(self, HIT_COUNT_STATE_SAVED);
        self->acceptedMark = 1;
        self->acceptedTime = g_gameClock.time;
    } else {
        SetHitCountColliderState(self, HIT_COUNT_STATE_FAILED);
    }
    notice.receiver = self;
    notice.source = request->source;
    self->desc->sendNotification(self, HIT_COUNT_NOTIFY_HIT, &notice);
    return 1;
}

// True while a hit is being played out (saved, failed or try again) or the accepted mark lasts.
s32 HasHitCountColliderAcceptedRequest(HitCountCollider* self)
{
    if (self->state <= HIT_COUNT_STATE_TRY_AGAIN) {
        if (self->state >= HIT_COUNT_STATE_SAVED) return 1;
    }
    return self->acceptedMark != 0;
}

// Ends a saved hit (slot finishHit): finishes the switched collider and drives again.
void FinishHitCountCollider(HitCountCollider* self)
{
    FinishSwitchedCollider(self);
    SetHitCountColliderState(self, HIT_COUNT_STATE_DRIVING);
}

// The reply of a hit-count collider's knockback request (context the object that touched it,
// receiver the collider): pushes the collider away from that object, horizontally (z dropped), at
// g_hitCountPushSpeed (setVelocity); with no distance between them it pushes along the x axis.
void PushRequesterAwayFromSender(void* context, void* receiver)
{
    PlacedObject* from = (PlacedObject*)context;
    PlacedObject* to = (PlacedObject*)receiver;
    Vec4 away;
    Vec4 velocity;
    Vu0::Q(away) = Vu0::Sub(Vu0::Q(to->worldPos), Vu0::Q(from->worldPos));
    away.z = 0.0f;
    u128 speed = Vu0::ScalarAt(g_hitCountPushSpeed);
    Vu0::Set(velocity, Vu0::MulX(Vu0::NormalizeOr(Vu0::Q(away), Vu0::Q(g_unitXVector)), speed));
    to->desc02()->setVelocity(to, &velocity);
}

// Hits the collider with a knockback request from requester (its applyHit), whose reply
// (PushRequesterAwayFromSender) pushes the collider away from requester.
void SendHitCountColliderRequest(HitCountCollider* self, BaseObject* requester)
{
    HitRequest request;
    InitHitRequest(&request, HIT_KIND_KNOCKBACK, requester);
    request.context = requester;
    request.onHit = PushRequesterAwayFromSender;
    self->desc05()->applyHit(self, (void*)&request);
}

// Changes the collider's state (a no-op for the current one). Leaving the saved state refills the
// hits and starts the accepted mark's timer; a hit (saved or failed) turns it to face away from its
// motion, spinning toward that heading, and empties the hits (a failure also tells the assist
// controller); each state plays its own animation, the try-again state showing its page over the
// failed state's last frame.
void SetHitCountColliderState(HitCountCollider* self, s32 state)
{
    Animation* anim;
    f32 startTime;
    if (state == self->state) return;
    if (self->state == HIT_COUNT_STATE_SAVED) {
        f32 now = g_gameClock.time;
        self->hitsLeft = HIT_COUNT_REFILL_HITS;
        self->markStartTime = now;
    }
    self->stickGain = 0.0f;
    // (Two tests, the upper bound first: one && reorders them into a range check.)
    if (state <= HIT_COUNT_STATE_FAILED) if (state >= HIT_COUNT_STATE_SAVED) {
        Vec4 spin;
        f32 motionHeading = ArctangentOfRatio(self->velocity.y, self->velocity.x);
        f32 awayHeading = WrapAngle(motionHeading + 3.14159274f);
        self->heading = awayHeading;
        self->aimHeading = awayHeading;
        spin = g_zeroVector;
        f32 facing = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
        ApproachAngleWithRamp(facing, self->heading, 0.0f, g_hitCountTurnRamp, &spin.z);
        self->desc02()->setSpin(self, (Vec4*)&spin);
        self->hitsLeft = 0;
        g_hitCountCaptionBShown = -1; // redraw the hits caption at once
        if (state == HIT_COUNT_STATE_FAILED) RaiseAssistForFailure(&g_assistController, 1.0f);
    }
    startTime = 0.0f;
    switch (state) {
    case HIT_COUNT_STATE_IDLE: anim = self->stateAnims[0]; break;
    case HIT_COUNT_STATE_DRIVING: anim = self->stateAnims[1]; break;
    case HIT_COUNT_STATE_SAVED:
        anim = self->stateAnims[2];
        self->markStartTime = HIT_COUNT_FLT_MAX; // the mark lasts until the state ends
        break;
    case HIT_COUNT_STATE_FAILED: anim = self->stateAnims[3]; break;
    case HIT_COUNT_STATE_TRY_AGAIN:
        SetPauseMenuLayerPage(&g_pauseMenuElement, 0, PAUSE_MENU_PAGE_TRY_AGAIN_2);
        anim = self->stateAnims[3];
        startTime = anim->length;
        break;
    }
    ReplaceAnimationPlayer(anim, self, 1, &self->animPlayer, startTime, 1.0f);
    self->state = state;
    self->stateTime = g_gameClock.time;
}

// Appends a place point (an object the script gives) to the collider's list.
void AddHitCountColliderId(HitCountCollider* self, BaseObject* point)
{
    s32 count = self->placePointCount;
    self->placePoints[count] = point;
    self->placePointCount = count + 1;
}

// Puts an item object back into play: when it is not attached, picks the place point farthest from
// the attached items (in x and y), fades the item in there and, for a player-flagged collider,
// gives it a random heading, speed and spin; the item is kept in the collider's item array.
void PlaceHitCountColliderItem(HitCountCollider* self, PlacedObject* item)
{
    s32 slot;
    // The item's slot in the array, or the next one.
    for (slot = 0; slot < self->itemCount; slot++) {
        if (self->items[slot] == item) {
            break;
        }
    }
    s32 countWithSlot = slot + 1;
    if (!IsObjectAttached(item)) {
        // The place point farthest from every attached item.
        Vec4 point;
        Vec4 best;
        best = g_zeroVector;
        f32 bestDistance = 0.0f;
        for (s32 i = 0; i < self->placePointCount; i++) {
            ConvertPositionToWorld(self->placePoints[i], &point);
            f32 nearest = HIT_COUNT_FLT_MAX;
            for (s32 j = 0; j < self->itemCount; j++) {
                PlacedObject* other = (PlacedObject*)self->items[j];
                if (IsObjectAttached(other)) {
                    u128 offset = Vu0::Sub(Vu0::Q(point), Vu0::Q(other->pos));
                    nearest = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(offset, offset))) <? nearest;
                }
            }
            if (bestDistance < nearest) {
                bestDistance = nearest;
                best = point;
            }
        }
        FadeInPlacedObject((Collider*)item, 1.0f);
        best.z = item->pos.z;
        item->desc02()->setPosition(item, &best);
        if (IsObjectOfKind(item, CLASS_PLAYER_FLAGGED_COLLIDER)) {
            Vec4 velocity;
            Vec4 spin;
            ComputePolarOffset((Vec3*)&velocity, RandomFloatInRange(-3.1415927f, 3.1415927f), RandomFloatInRange(g_hitCountItemSpeedRange[0], g_hitCountItemSpeedRange[1]), 0.0f);
            item->desc02()->setVelocity(item, &velocity);
            Vu0::Set(spin, Vu0::FromFloats(0.0f, 0.0f, RandomFloatInRange(g_hitCountItemSpinRange.c[0], g_hitCountItemSpinRange.c[1])));
            item->desc02()->setSpin(item, &spin);
        }
    }
    self->items[slot] = item;
    self->itemCount = countWithSlot >? self->itemCount;
}
