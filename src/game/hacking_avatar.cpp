// SPDX-License-Identifier: CC0-1.0
// The avatar Bentley drives through the computer in Bentley Comes Through (HackingAvatar): it collects
// the security codes and shoots what is in its way.
#include "common.h"
#include "game_clock.h"
#include "hit_kind.h"
#include "button_code.h"
#include "outline_pulse.h"
#include "pause_menu_page.h"
#include "caption_speaker.h"
#include "vu0.h"
#include "base_object.h"
#include "hacking_avatar.h"
#include "camera.h"
#include "screen_element.h"
#include "shapes.h"
#include "value_range.h"
#include "pose_source.h"
#include "animation.h"
#include "hit_request.h"
#include "pad_record.h"
#include "object_finder.h"
#include "state_walker.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/triggered_effect.h"
#include "functions/object_finder.h"
#include "functions/game_progress.h"
#include "functions/matrix.h"
#include "functions/explosive_hat.h"
#include "functions/placed_object.h"
#include "functions/animation.h"
#include "functions/object_class.h"
#include "functions/point_object.h"
#include "functions/assist_controller.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/world_builtins.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "class_id.h"
#include "heading_direction.h"
#include "math_constants.h"
#include "functions/pause_menu.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/cosine.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/hacking_avatar.h"
#include "functions/pad_input.h"
#include "functions/screen_element.h"
#include "scalar_math.h"
#include "level_data_ids.h"
#include "unaligned_word.h"

// The avatar's states (SetHackingAvatarState).
enum HackingAvatarState {
    HACKING_AVATAR_STATE_NONE = -1,
    HACKING_AVATAR_STATE_IDLE = 0,
    HACKING_AVATAR_STATE_DRIVING = 1,
    HACKING_AVATAR_STATE_SAVED = 2,      // hit, but a lucky charm saves it
    HACKING_AVATAR_STATE_FAILED = 3,     // hit without one
    HACKING_AVATAR_STATE_TRY_AGAIN = 4,  // the try-again page is up
};

// The health bars at the start, and after a lucky charm saved it.
#define HACKING_AVATAR_START_HITS 5
#define HACKING_AVATAR_REFILL_HITS 3
// How long, after the clip of a hit a charm saved it from, another hit only knocks it back, in seconds.
#define HACKING_AVATAR_RECOVER_DURATION 2.0f
// Its outline's color: green, and the red it flashes while it recovers.
#define HACKING_AVATAR_COLOR_NORMAL 0x8010FF00
#define HACKING_AVATAR_COLOR_HIT 0x800000FF

ObjectLink g_hackingAvatarLinks[] = {
    { OBJECT_LINK_NO_START, HACKING_TURRET_ID, offsetof(HackingAvatar, turret) },
    { OBJECT_LINK_NO_START, HACKING_EXHAUST_SPAWNER_ID, offsetof(HackingAvatar, exhaustSpawner) },
    { OBJECT_LINK_OPTIONAL, CHARM_DISPLAY1_ID, offsetof(HackingAvatar, collector.charmDisplays[1]) },
    { OBJECT_LINK_OPTIONAL, CHARM_DISPLAY2_ID, offsetof(HackingAvatar, collector.charmDisplays[2]) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, CHARM_ANCHOR_ID, offsetof(HackingAvatar, collector.charmAnchor) },
    { 0, HACKING_GRAPH_ID, offsetof(HackingAvatar, walkerGraph) },
    { 0, HACKING_IDLE_CLIP, offsetof(HackingAvatar, stateAnims[HACKING_AVATAR_STATE_IDLE]) },
    { 0, HACKING_DRIVING_CLIP, offsetof(HackingAvatar, stateAnims[HACKING_AVATAR_STATE_DRIVING]) },
    { 0, HACKING_SAVED_CLIP, offsetof(HackingAvatar, stateAnims[HACKING_AVATAR_STATE_SAVED]) },
    { 0, HACKING_FAILED_CLIP, offsetof(HackingAvatar, stateAnims[HACKING_AVATAR_STATE_FAILED]) },
    { 0, HACKING_BODY_MODEL_ID, offsetof(HackingAvatar, bodyModel) },
    { 0, HACKING_HIT_CLIP, offsetof(HackingAvatar, hitClip) },
};
s32 g_hackingCodeTotal = 13;
f32 g_hackingAvatarHitRadius = 150.0f;
PaddedQuadratic g_hackingAvatarStepScaleCurve = { { 0.2f, 0.0f, 0.0f } };
RampProfileHead g_hackingAvatarAimRamp = { 40.0f, 0.0f, 0.3f };
PaddedQuadratic g_hackingAvatarHitFadeCurve = { { 1.0f, 0.0f, -0.75f } };
PaddedQuadratic g_hackingAvatarHitPulseCurve = { { 0.7f, 0.3f, 0.0f } };
// The top speed; the second value is unused.
f32 g_hackingAvatarTopSpeed[] = { 1200.0f, 1.0f };
f32 g_hackingAvatarMinAccelScale = 0.25f;
f32 g_hackingAvatarMaxAcceleration = 3000.0f;
f32 g_hackingAvatarMinExhaustScale = 0.1f;
RampProfileHead g_hackingAvatarTurnRamp = { 20.0f, 0.0f, 0.3f };
f32 g_hackingAvatarPushSpeed = 1000.0f;
ValueRange g_hackingAvatarItemSpeedRange = { 0.0f, 300.0f };
ValueRange g_hackingAvatarItemSpinRange[] = { { -1.0f, 1.0f }, { 0.0f, 0.0f } }; // the second is unused

void InitHackingAvatar(HackingAvatar* self)
{
    InitControllable(self);
    self->state = HACKING_AVATAR_STATE_NONE;
    self->hitsLeft = HACKING_AVATAR_START_HITS;
}

void StartHackingAvatar(HackingAvatar* self)
{
    StartPlacedObject(self);
    self->baseRadius = self->sphereRadius;
    ResolveObjectLinks(self, ARRAY_COUNT(g_hackingAvatarLinks), g_hackingAvatarLinks);
    self->walker = CreateStateWalker(self->walkerGraph, self, STATE_WALKER_KEY_NONE, 0);
    self->heading = GetRotationHeading(self->rot);
    self->aimHeading = GetRotationHeading(self->turret->rot);
    self->exhaustRate = self->exhaustSpawner->rateRange;
    CounterCaption* codeCaption = &g_hackingCodeCaption;
    CounterCaption* hitsCaption = &g_hackingHitsCaption;
    STORE_POINTER(&codeCaption->target, &self->codesCollected);
    STORE_POINTER(&hitsCaption->target, &self->hitsLeft);
    codeCaption->limit = &g_hackingCodeTotal;
    hitsCaption->rate = 4.0f;
    SetWorldHudOwner(self->world, self);
    self->items[self->itemCount++] = self;
    SetHackingAvatarState(self, HACKING_AVATAR_STATE_DRIVING);
}

// Counts the code it touched and takes it out of the world, setting off its effect.
static inline void CollectTouchedCode(HackingAvatar* self)
{
    TriggeredEffect* effect = (TriggeredEffect*)FindFirstObjectOfClass(
        self->world, OBJECT_SEARCH_DESCENDANTS | OBJECT_SEARCH_UNATTACHED, CLASS_TRIGGERED_EFFECT, self->collectedCode);
    if (effect) {
        TriggerEffect(effect);
    }
    self->codesCollected++;
    self->collectedCode->desc->removeFromParent(self->collectedCode);
    self->collectedCode = NULL;
}

// Slows the game down and swells the avatar while the clip of a hit plays, and puts both back afterwards.
static inline void UpdateHackingAvatarHitEffects(HackingAvatar* self)
{
    f32 progress;
    if (self->hitPlayer) {
        progress = self->hitPlayer->time / self->hitPlayer->anim->length;
        g_stepScale = g_unitRange.Limit(g_hackingAvatarStepScaleCurve.Eval(progress));
    } else {
        g_stepScale = 1.0f;
        progress = 0.0f;
    }
    f32 radius = progress * g_hackingAvatarHitRadius + (1.0f - progress) * self->baseRadius;
    self->outerRadius = radius;
    self->sphereRadius = radius;
}

// Colors its outlines, which flash red while it recovers: at full strength during the hit's clip and then fading to a
// quarter over HACKING_AVATAR_RECOVER_DURATION.
static inline void ColorHackingAvatarOutlines(HackingAvatar* self)
{
    AlignedRgba color;
    AlignedRgba hitColor;
    color.word = HACKING_AVATAR_COLOR_NORMAL;
    hitColor.word = HACKING_AVATAR_COLOR_HIT;
    if (self->recovering) {
        // How far the recovery has got, from 0 to 1.
        f32 fade = self->state != HACKING_AVATAR_STATE_SAVED
            ? (g_gameClock.time - self->stateTime) / HACKING_AVATAR_RECOVER_DURATION : 0.0f;
        f32 pulse = Cosine((g_gameClock.time - self->hitTime) * OUTLINE_PULSE_RATE);
        f32 hit = g_unitRange.Limit(g_hackingAvatarHitFadeCurve.Eval(fade))
            * g_unitRange.Limit(g_hackingAvatarHitPulseCurve.Eval(pulse));
        f32 normal = 1.0f - hit;
        color.r = (s32)(normal * color.r + hit * hitColor.r);
        color.g = (s32)(normal * color.g + hit * hitColor.g);
        color.b = (s32)(normal * color.b + hit * hitColor.b);
    }
    SetObjectTreeOutlineColor(self, color.word);
}

// Collects the code it touched and takes the hits noted since its last update. A hit that takes a health
// bar slows the game down and swells the avatar, which pushes away what is around it.
void UpdateHackingAvatar(HackingAvatar* self, f32 dt)
{
    UpdateControllable(self, dt);
    if (self->collectedCode) {
        CollectTouchedCode(self);
    }
    if (self->touchedItem) {
        KnockBackHackingAvatar(self, self->touchedItem);
        self->touchedItem = NULL;
    }
    if (self->hitPlayer) {
        StopAndClearFinishedAnimationPlayer(&self->hitPlayer);
    } else if (self->hitPending) {
        CreateAnimationPlayerForObject(self->hitClip, self, 0.0f, 1.0f, 0, &self->hitPlayer);
        self->hitsLeft--;
        g_hackingHitsCaption.shownCount = -1; // redraw it at once
    }
    self->hitPending = 0;
    UpdateHackingAvatarHitEffects(self);
    if (self->recovering && g_gameClock.time - self->hitEndTime > HACKING_AVATAR_RECOVER_DURATION) {
        self->recovering = 0;
    }
    f32 heading = GetRotationHeading(self->rot);
    Mat3 aimTurn;
    Mat3 aimRotation;
    BuildAxisAngleMatrix(&g_unitZVector, self->aimHeading - heading, &aimTurn);
    ApproachRotationWithRamp(&self->turret->rot, &aimTurn, &g_hackingAvatarAimRamp, dt, &aimRotation, NULL);
    self->turret->descriptor()->setRotation(self->turret, &aimRotation);
    ColorHackingAvatarOutlines(self);
    self->exhaustSpawner->rateRange.lo = self->exhaustScale * self->exhaustRate.lo;
    self->exhaustSpawner->rateRange.hi = self->exhaustScale * self->exhaustRate.hi;
    self->exhaustSpawner->rateInterval = 0.0f;
}

// Shows the counts of codes and of health bars, unless a menu or a fade covers the screen.
void ShowHackingAvatarCounters()
{
    if (AreMenusAndFadeClear()) {
        g_hackingCodeCaption.vt->show(&g_hackingCodeCaption);
        g_hackingHitsCaption.vt->show(&g_hackingHitsCaption);
    } else {
        g_hackingCodeCaption.vt->hide(&g_hackingCodeCaption);
        g_hackingHitsCaption.vt->hide(&g_hackingHitsCaption);
    }
}

// The left stick drives, the right stick aims the turret and fires. Once the clip of a hit is over,
// the avatar drives on or the try-again page comes up.
void ControlHackingAvatar(HackingAvatar* self, PadRecord* pad, f32 dt)
{
    AnimationPlayer* statePlayer = self->animPlayer;
    if (statePlayer && statePlayer->speed == 0.0f) {
        switch (self->state) {
        case HACKING_AVATAR_STATE_SAVED:
            self->descriptor()->finishHit(self);
            break;
        case HACKING_AVATAR_STATE_FAILED:
            SetHackingAvatarState(self, HACKING_AVATAR_STATE_TRY_AGAIN);
            break;
        }
    }
    if (self->state != HACKING_AVATAR_STATE_DRIVING) {
        self->accelScale = g_hackingAvatarMinAccelScale;
        self->desiredVelocity = g_zeroVector;
    } else {
        if (pad->leftStick.magnitude > 0.0f) {
            ComputeCameraRelativeStickHeading(g_camera, pad, CAMERA_RELATIVE_STICK_LEFT, &self->heading);
        }
        f32 topSpeed = g_hackingAvatarTopSpeed[0];
        self->accelScale = MaxF(g_hackingAvatarMinAccelScale, pad->leftStick.magnitude);
        ComputePolarOffset(&self->desiredVelocity, self->heading, topSpeed * pad->leftStick.magnitude, 0.0f);
        self->exhaustScale = MaxF(g_hackingAvatarMinExhaustScale, pad->leftStick.magnitude);
        if (pad->rightStick.magnitude > 0.0f) {
            ComputeCameraRelativeStickHeading(g_camera, pad, CAMERA_RELATIVE_STICK_RIGHT, &self->aimHeading);
            if (self->walker) {
                SetStateWalkerTarget(self->walker, WALKER_KEY_ATTACK);
            }
        } else if (self->walker) {
            SetStateWalkerTarget(self->walker, WALKER_KEY_IDLE);
        }
    }
    HandleStepSequenceSkipButtons(self, pad);
    ResetRootRestFrames(self);
}

// Turns the avatar toward its heading and accelerates it toward desiredVelocity.
void StepHackingAvatar(HackingAvatar* self, f32 dt)
{
    Mat3 facing;
    Vec4 accel;
    StepCollider(self, dt);
    BuildYawPitchMatrix(self->heading, 0.0f, &facing);
    TurnColliderTowardRotation(self, dt, &facing, &g_hackingAvatarTurnRamp);
    Vu0::Q(accel) = Vu0::Sub(Vu0::Q(self->desiredVelocity), Vu0::Q(self->velocity));
    ClampVectorLength(&accel, &accel, g_hackingAvatarMaxAcceleration * self->accelScale * dt);
    Vu0::Q(accel) = Vu0::DivX(Vu0::Q(accel), Vu0::Scalar(dt));
    AddColliderForce(self, &accel);
}

// Notes what the avatar touched, for its update: a loose item takes a health bar or, with none left,
// knocks the avatar back; a code is collected.
void NoteHackingAvatarContact(HackingAvatar* self, BodyContact* contact, s32 end)
{
    ContactEnd* other = &contact->end[1 - end];
    if (IsObjectOfKind(other->body, CLASS_STRIKE_BREAKABLE)) {
        if (self->hitsLeft > 0) {
            self->hitPending = 1;
        } else if (!self->hitPlayer) {
            self->touchedItem = other->body;
        }
    } else if (MatchesObjectId(other->body, HACKING_CODE_ID)) {
        self->collectedCode = other->body;
    }
}

// While a hit swells the avatar, its surface moves outward, and pushes what it touches.
void ResolveHackingAvatarContact(HackingAvatar* self, BodyContact* contact, s32 end)
{
    AnimationPlayer* hitPlayer = self->hitPlayer;
    if (hitPlayer) {
        u128 velocity = Vu0::Q(contact->end[end].velocity);
        u128 growthSpeed = Vu0::Scalar((g_hackingAvatarHitRadius - self->baseRadius) / hitPlayer->anim->length);
        u128 outward = Vu0::Sub(Vu0::Q(contact->end[end].point), Vu0::Q(self->worldPos));
        Vu0::Q(contact->end[end].velocity) = Vu0::MulAddX(velocity, Vu0::Normalize(outward), growthSpeed);
    }
}

s32 IsHackingAvatarImmuneToHit(HackingAvatar* self, s32 kind)
{
    if ((g_buttonCodeFlags & BUTTON_CODE_FLAG_INVINCIBLE) || IsPadSelectFlagHeld(self->world)) {
        return 1;
    }
    return 0;
}

// Knocks the avatar back. Unless it is still recovering from another hit, a lucky charm then saves it, or
// without one it fails.
s32 ApplyHitToHackingAvatar(HackingAvatar* self, HitRequest* request)
{
    if (self->descriptor()->isImmuneToHit(self, request->kind)) {
        return 0;
    }
    if (request->kind == HIT_KIND_KNOCKBACK && request->onHit) {
        request->onHit(request->context, self);
    }
    switch (self->state) {
    case HACKING_AVATAR_STATE_SAVED:
    case HACKING_AVATAR_STATE_FAILED:
    case HACKING_AVATAR_STATE_TRY_AGAIN:
        return 1;
    }
    if (self->recovering != 0) {
        return 1;
    }
    if (HasLuckyCharm()) {
        SetHackingAvatarState(self, HACKING_AVATAR_STATE_SAVED);
        self->recovering = 1;
        self->hitTime = g_gameClock.time;
    } else {
        SetHackingAvatarState(self, HACKING_AVATAR_STATE_FAILED);
    }
    SendHitNotice(self, request->source);
    return 1;
}

s32 GetHackingAvatarHitPhase(HackingAvatar* self)
{
    switch (self->state) {
    case HACKING_AVATAR_STATE_SAVED:
    case HACKING_AVATAR_STATE_FAILED:
    case HACKING_AVATAR_STATE_TRY_AGAIN:
        return HIT_PHASE_HURT;
    }
    return self->recovering ? HIT_PHASE_HURT : HIT_PHASE_NONE;
}

void FinishHackingAvatarHit(HackingAvatar* self)
{
    FinishControllableHit(self);
    SetHackingAvatarState(self, HACKING_AVATAR_STATE_DRIVING);
}

// The hit callback of a knockback: pushes the avatar away from the object that hit it.
void PushHackingAvatarAway(void* hitter, void* avatar)
{
    PlacedObject* from = (PlacedObject*)hitter;
    PlacedObject* to = (PlacedObject*)avatar;
    Vec4 away;
    Vec4 velocity;
    Vu0::Q(away) = Vu0::Sub(Vu0::Q(to->worldPos), Vu0::Q(from->worldPos));
    away.z = 0.0f;
    u128 speed = Vu0::LoadScalar(g_hackingAvatarPushSpeed);
    Vu0::Set(velocity, Vu0::MulX(Vu0::NormalizeOr(Vu0::Q(away), Vu0::Q(g_unitXVector)), speed));
    to->descriptor()->setVelocity(to, &velocity);
}

void KnockBackHackingAvatar(HackingAvatar* self, BaseObject* hitter)
{
    HitRequest request;
    InitHitRequest(&request, HIT_KIND_KNOCKBACK, (PlacedObject*)hitter);
    request.context = hitter;
    request.onHit = PushHackingAvatarAway;
    self->descriptor()->applyHit(self, &request);
}

// Enters a state and starts its clip. A hit empties the health bars and spins the avatar around to face against its
// motion, so toward what has just knocked it back; the end of the saved state gives it some of them back.
void SetHackingAvatarState(HackingAvatar* self, s32 state)
{
    if (state == self->state) {
        return;
    }
    if (self->state == HACKING_AVATAR_STATE_SAVED) {
        self->hitEndTime = g_gameClock.time;
        self->hitsLeft = HACKING_AVATAR_REFILL_HITS;
    }
    self->exhaustScale = 0.0f;
    switch (state) {
    case HACKING_AVATAR_STATE_SAVED:
    case HACKING_AVATAR_STATE_FAILED: {
        Vec4 spin;
        self->heading = WrapAngle(ArctangentOfRatio(self->velocity.y, self->velocity.x) + PI);
        self->aimHeading = self->heading;
        spin = g_zeroVector;
        f32 facing = GetRotationHeading(self->rot);
        ApproachAngleWithRamp(facing, self->heading, 0.0f, &g_hackingAvatarTurnRamp, &spin.z);
        self->descriptor()->setSpin(self, &spin);
        self->hitsLeft = 0;
        g_hackingHitsCaption.shownCount = -1; // redraw it at once
        if (state == HACKING_AVATAR_STATE_FAILED) {
            RaiseAssistForFailure(&g_assistController, 1.0f);
        }
        break;
    }
    }
    Animation* anim;
    f32 startTime = 0.0f;
    switch (state) {
    case HACKING_AVATAR_STATE_IDLE:
        anim = self->stateAnims[HACKING_AVATAR_STATE_IDLE];
        break;
    case HACKING_AVATAR_STATE_DRIVING:
        anim = self->stateAnims[HACKING_AVATAR_STATE_DRIVING];
        break;
    case HACKING_AVATAR_STATE_SAVED:
        anim = self->stateAnims[HACKING_AVATAR_STATE_SAVED];
        self->hitEndTime = TIME_NEVER;
        break;
    case HACKING_AVATAR_STATE_FAILED:
        anim = self->stateAnims[HACKING_AVATAR_STATE_FAILED];
        break;
    case HACKING_AVATAR_STATE_TRY_AGAIN:
        SetPauseMenuLayerPage(&g_pauseMenuElement, PAUSE_MENU_LAYER_MENU, PAUSE_MENU_PAGE_MINIGAME_TRY_AGAIN);
        anim = self->stateAnims[HACKING_AVATAR_STATE_FAILED];
        startTime = anim->length;
        break;
    }
    ReplaceAnimationPlayer(anim, self, ANIMATION_PLAYER_FOLLOW_CURVES, &self->animPlayer, startTime, 1.0f);
    self->state = state;
    self->stateTime = g_gameClock.time;
}

void AddHackingAvatarPlacePoint(HackingAvatar* self, BaseObject* point)
{
    // Bug: nothing checks that the list has room.
    self->placePoints[self->placePointCount++] = point;
}

// Puts an item that is out of play back into it, at the place point farthest from every other item and
// the avatar; a loose item drifts off at random.
void PlaceHackingAvatarItem(HackingAvatar* self, PlacedObject* item)
{
    s32 slot;
    for (slot = 0; slot < self->itemCount; slot++) {
        if (self->items[slot] == item) {
            break;
        }
    }
    if (!IsObjectAttached(item)) {
        Vec4 point;
        Vec4 best = g_zeroVector;
        f32 bestDistance = 0.0f;
        for (s32 i = 0; i < self->placePointCount; i++) {
            ConvertPositionToWorld(self->placePoints[i], &point);
            f32 nearest = F32_MAX;
            for (s32 j = 0; j < self->itemCount; j++) {
                PlacedObject* other = self->items[j];
                if (IsObjectAttached(other)) {
                    nearest = MinF(Vu0::DistanceXY(point, other->pos), nearest);
                }
            }
            if (bestDistance < nearest) {
                bestDistance = nearest;
                best = point;
            }
        }
        FadeInPlacedObject(item, 1.0f);
        best.z = item->pos.z;
        item->descriptor()->setPosition(item, &best);
        if (IsObjectOfKind(item, CLASS_STRIKE_BREAKABLE)) {
            Vec4 velocity;
            Vec4 spin;
            ComputePolarOffset(&velocity, RandomFloatInRange(-PI, PI), g_hackingAvatarItemSpeedRange.Random(), 0.0f);
            item->descriptor()->setVelocity(item, &velocity);
            Vu0::Set(spin, Vu0::FromFloats(0.0f, 0.0f, g_hackingAvatarItemSpinRange[0].Random()));
            item->descriptor()->setSpin(item, &spin);
        }
    }
    self->items[slot] = item; // Bug: nothing checks that the list has room.
    self->itemCount = MaxInt(slot + 1, self->itemCount);
}
