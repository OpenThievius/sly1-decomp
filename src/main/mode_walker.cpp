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
#include "gs_registers.h"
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
    u16 held;               // 0xA8: ControlModeWalker tests PAD_BUTTON_SQUARE
    u16 pressed;            // 0xAA: ControlModeWalker tests and clears PAD_BUTTON_CROSS
};

struct SpritePackets {
    s32 count;
    u8* data;               // the quadwords, a GIF tag first
};

struct SpriteIcon {
    u8 pad00[0x1C];
    SpritePackets* packets;     // 0x1C
};

// [inference: the walker is a turret Sly rides; its reticle's Up follows GAME_OPTION_INVERT_TURRET]

// ModeWalker::walkerMode (SetModeWalkerMode).
enum ModeWalkerMode {
    MODE_WALKER_MODE_OFF = 0,       // parked: the pickup reach is off
    MODE_WALKER_MODE_READY = 1,     // ridden and aiming: Square fires, hits are taken
    MODE_WALKER_MODE_HIT = 2,       // a lucky charm took a hit: it shakes until Cross in the window or the clip ends
    MODE_WALKER_MODE_THROWN = 3,    // hit without a charm: the player is thrown off
};

// The keys of the walker's state walker, and the events of their clips.
enum ModeWalkerKey {
    MODE_WALKER_KEY_OFF = 0x35E,
    MODE_WALKER_KEY_READY = 0x35F,
    MODE_WALKER_KEY_FIRE = 0x360,           // while Square is held
    MODE_WALKER_KEY_HIT = 0x361,
    MODE_WALKER_KEY_THROWN = 0x362,
    MODE_WALKER_EVENT_PRESS_WINDOW_OPEN = 0x15E,    // pressArmed set: Cross now recovers from a hit
    MODE_WALKER_EVENT_PRESS_WINDOW_CLOSE = 0x15F,   // pressArmed cleared
};
#define MODE_WALKER_FIRE_BUTTON PAD_BUTTON_SQUARE
#define MODE_WALKER_RECOVER_BUTTON PAD_BUTTON_CROSS
#define MODE_WALKER_ANIM_EVENT_NOTIFICATION 0x13    // an animation player's clip event
#define MODE_WALKER_HIT_NOTICE_NOTIFICATION 0x17    // a hit was taken, to the listeners
#define MODE_WALKER_RETICLE_ICON 0x36A              // the reticle's animation record
#define MODE_WALKER_FLOAT_MAX 3.40282347e+38f       // "never" for a time, "none yet" for a score

// The reticle's screen: its aim runs -1..1 across 640 by 492.8 square pixels, which are drawn into
// 224 lines at the centre (2048, 2048) of the GS's coordinate space, in 1/16 pixel units.
#define RETICLE_HALF_WIDTH 320.0f
#define RETICLE_HALF_HEIGHT 246.400009f
#define RETICLE_GS_LEFT 1728.0f                 // 2048 - 320
#define RETICLE_GS_TOP 1936.0f                  // 2048 - 112
#define RETICLE_LINE_SCALE 0.45454547f          // 224 lines / 492.8
#define RETICLE_GS_SUBPIXELS 16.0f
#define RETICLE_PRIM (GS_PRIM_TRIANGLE_STRIP | GS_PRIM_GOURAUD | GS_PRIM_TEXTURED | GS_PRIM_BLEND)
#define RETICLE_TEST GS_TEST(0, 0, 0, 0, 0, 0, 1, GS_ZTEST_ALWAYS)
#define RETICLE_OPAQUE_WHITE 0x80FFFFFF
#define MODE_WALKER_TINT_COLOR 0x800000A0       // the pulse's red (bytes r, g, b, a)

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
// hangs the follow part on a matrix attachment and notes its offset in the aim part's frame, enters
// MODE_WALKER_MODE_READY, and gives the reticle its icon with zero alpha.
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
    SetModeWalkerMode(self, MODE_WALKER_MODE_READY);
    self->paceChangeTime = MODE_WALKER_FLOAT_MAX;
    AimReticle* reticle = &g_spinningSpriteElement;
    ((F32P*)&reticle->alphaScale)->v = 0.0f;
    reticle->icon = FindAnimRecord(MODE_WALKER_RETICLE_ICON);
}

// Per-frame control of the mode walker: when ready, holding Square sends its state walker to the
// fire key and releasing it back; after a charm hit, Cross pressed while the clip's window is open
// recovers early. While on the ready or fire key it steers the reticle (with a blank pad while hit)
// and turns its parts toward it.
// The rotation's weight is a Scalar passed straight to MulX (its expand-time slot, a scalar's
// memory, stored after the product as retail's is), and turn and the axis are declared after
// that statement: the slot is freed there and the axis takes it (retail's 0x50, between d and m2).
void ControlModeWalker(ModeWalker* self, PadStick* pad, f32 dt)
{
    s32 currentKey;
    s32 targetKey;
    Mat3 rot;
    Vec4 aimPoint;
    Vec4 offset;
    f32 angle;
    ControlPathFollower(self, (PadRecord*)pad, dt);
    GetStateWalkerCurrentKey(self->stateWalker, &currentKey);
    GetStateWalkerTargetKey(self->stateWalker, &targetKey);
    // The pad drives the state walker by mode
    switch (self->walkerMode) {
    case MODE_WALKER_MODE_READY:
        if ((pad->held & MODE_WALKER_FIRE_BUTTON) != 0) {
            SetStateWalkerTarget(self->stateWalker, MODE_WALKER_KEY_FIRE);
        } else {
            SetStateWalkerTarget(self->stateWalker, MODE_WALKER_KEY_READY);
        }
        break;
    case MODE_WALKER_MODE_HIT:
        if (currentKey == MODE_WALKER_KEY_READY) {
            self->desc05()->finishHit(self);
        } else {
            if ((pad->pressed & MODE_WALKER_RECOVER_BUTTON) != 0) {
                ClearPadPressedBits((PadRecord*)pad, MODE_WALKER_RECOVER_BUTTON);
                self->buttonPressTime = g_gameTime;
            }
            if (self->pressArmed != 0 && g_gameTime - self->buttonPressTime < g_walkerButtonPressWindow) {
                self->desc05()->finishHit(self);
                TeleportStateWalker(self->stateWalker, MODE_WALKER_KEY_READY);
                GetStateWalkerCurrentKey(self->stateWalker, &currentKey);
                GetStateWalkerTargetKey(self->stateWalker, &targetKey);
            }
        }
        break;
    }
    // On the ready or fire key (an unsigned compare), not on the way elsewhere
    if ((u32)(currentKey - MODE_WALKER_KEY_READY) < 2) {
        if (targetKey == -1 || targetKey == MODE_WALKER_KEY_READY || targetKey == MODE_WALKER_KEY_FIRE) {
            if (self->walkerMode == MODE_WALKER_MODE_HIT) {
                pad = (PadStick*)&g_blankPadRecord;
            }
            SteerWalkerAimAtNearestTarget(&g_spinningSpriteElement, pad);
            // Turn the side part upright, square to the camera's view
            Vu0::Q(rot.r[2]) = Vu0::Q(self->worldRot.r[2]);
            u128 side = Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(rot.r[2]), Vu0::Q(*(Vec4*)g_camera->rotation)), *(u128*)&self->worldRot.r[1]);
            Vu0::Q(rot.r[1]) = side;
            Vu0::Q(rot.r[0]) = Vu0::Cross(side, Vu0::Q(rot.r[2]));
            TransformRotationBetweenFrames(0, (PlacedObject*)(self->sidePart->parent), &rot, &rot);
            ApproachRotationWithRamp(&self->sidePart->rot, &rot, (RampProfile*)g_walkerRotationRamp, dt, &rot, 0);
            self->sidePart->desc02()->setRotation(self->sidePart, &rot);
            // Point the aim part at the reticle's place in the world
            UnprojectCameraPoint(g_camera, (f32*)g_modeWalkerScreenPoint, &aimPoint);
            Vu0::Q(offset) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(self->aimPart->worldPos));
            BuildBasisFromXAndZHint(&offset, &g_unitZVector, &rot);
            TransformRotationBetweenFrames(0, (PlacedObject*)(self->aimPart->parent), &rot, &rot);
            self->aimPart->desc02()->setRotation(self->aimPart, &rot);
            // The follow part takes a share of the aim's turn and of its offset
            u128 restOffset = Vu0::Q(self->followOffset);
            u128 turnedOffset = Vu0::RotateUntied(rot, restOffset);
            Vu0::Q(offset) = Vu0::MulX(Vu0::Sub(turnedOffset, restOffset), Vu0::ScalarAt(g_modeWalkerAimShare));
            Mat3 turn;
            Vec4 axis;
            TransformDirectionBetweenFrames((PlacedObject*)self->aimPart->parent, (PlacedObject*)self->followPart->parent, &offset, &self->followAttachment->pos);
            MultiplyMatrices3x3(&self->aimPart->initialRot, &rot, &turn);
            TransformRotationBetweenFrames((PlacedObject*)self->aimPart->parent, (PlacedObject*)self->followPart->parent, &turn, &turn);
            MatrixToAxisAngle(&turn, &angle, &axis);
            BuildAxisAngleMatrix(&axis, g_modeWalkerAimShare * angle, &self->followAttachment->rot);
            ClearRootTries(self);
        }
    }
}

// Per-frame update of the mode walker: updates it as a path follower, then hands each part it
// touched of part mode 1 or 4 a knockback, offered up that part's owner chain (slot 71, prepareHit)
// until one takes it, and applies the request to itself. Then it eases the follow part's springs in
// after a pulse and ends a pulse 2 s into its fade.
void UpdateModeWalkerObject(ModeWalker* self, f32 dt)
{
    s32 request[4];
    UpdatePathFollower(self, dt);
    if (self->contactChainHead != 0) {
        BodyContact* contact = (BodyContact*)self->contactChainHead;
        do {
            s32 selfIsSecond = (contact->end[0].body != self);
            Collider* part = contact->end[1 - selfIsSecond].part;
            while (part != 0 && part->partMode == 0) part = (Collider*)part->parent;
            if (part != 0 && (part->partMode == 1 || part->partMode == 4)) {
                InitHitRequest((HitRequest*)request, HIT_KIND_KNOCKBACK, part);
                while (part != 0) {
                    if (((s32 (*)(Collider*, BodyContact*, void*))part->desc03()->prepareHit)(part, contact, request) != 0) break;
                    part = (Collider*)part->parent;
                }
                ((SwitchedColliderDescriptor*)self->desc)->applyHit(self, request);
            }
            contact = contact->next;
        } while (contact != 0);
        FreePooledContactChain((World*)self->world, (BodyContact*)self->contactChainHead);
        self->contactChainHead = 0;
    }
    // The follow part's springs ramp up along a curve of the time since the pulse began
    f32 sincePulse = g_gameClock.time - self->pulseStartTime;
    f32 ramp = g_modeWalkerSpringRampCurve[0] + sincePulse * (g_modeWalkerSpringRampCurve[1] + sincePulse * g_modeWalkerSpringRampCurve[2]);
    f32 springScale = g_unitRange.Limit(ramp);
    SetScaledPositionSpring(self->followPart, springScale * g_modeWalkerPositionSpring);
    SetScaledRotationSpring(self->followPart, springScale * g_modeWalkerRotationSpring);
    if (self->pulseActive != 0 && self->walkerMode != MODE_WALKER_MODE_HIT && g_gameClock.time - self->pulseFadeStart > 2.0f) self->pulseActive = 0;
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

// Recomputes the walker's frame after it moved: updates the path follower frame and, when it rides
// a path and has a frame object, places that object at the path's point for the walker's time,
// turned by the walker's and its own rest rotations and by a basis along the path's direction.
void RecomputeModeWalker(ModeWalker* self)
{
    RecomputePathFollowerFrame(self);
    if (self->path != 0 && self->pathFrameObject != 0) {
        Vec4 pos;
        Vec4 dir;
        Mat3 restRot;
        Mat3 frameRot;
        PathCurve* curve = self->path->curve;
        void (*sampleAtTime)(PathCurve*, f32, Vec4*, Vec4*) = curve->vt->sampleAtTime;
        if (sampleAtTime) {
            sampleAtTime(curve, self->pathTime, &pos, &dir);
        }
        MultiplyMatrices3x3(&self->initialRot, &self->pathFrameObject->initialRot, &restRot);
        BuildBasisFromXAndZHint(&dir, &g_unitZVector, &frameRot);
        // frameRot's rows each turned by restRot
        u128 r0 = Vu0::Q(restRot.r[0]);
        u128 r1 = Vu0::Q(restRot.r[1]);
        u128 r2 = Vu0::Q(restRot.r[2]);
        u128 x = Vu0::RotateRows(r0, r1, r2, Vu0::Q(frameRot.r[0]));
        u128 y = Vu0::RotateRows(r0, r1, r2, Vu0::Q(frameRot.r[1]));
        u128 z = Vu0::RotateRows(r0, r1, r2, Vu0::Q(frameRot.r[2]));
        Mat3 rot;
        SetMatrixRows(rot, x, y, z);
        frameRot = rot;
        self->pathFrameObject->desc02()->setPosition(self->pathFrameObject, &pos);
        self->pathFrameObject->desc02()->setRotation(self->pathFrameObject, &frameRot);
    }
}

// Activation handler: activates the path follower, then shows the reticle aimed straight ahead
// (0, 0, 2000); on deactivation it hides the reticle and ends the pulse.
void HandleModeWalkerActivation(ModeWalker* self, void* active)
{
    HandlePathFollowerActivation(self, active);
    if (active) {
        AimReticle* reticle = &g_spinningSpriteElement;
        reticle->vt->setMode(reticle, SCREEN_ELEMENT_MODE_SHOWN);
        Vu0::Q(reticle->aim) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
    } else {
        g_spinningSpriteElement.vt->setMode(&g_spinningSpriteElement, SCREEN_ELEMENT_MODE_HIDDEN);
        self->pulseActive = 0;
    }
}

// Draw hook that tints the walker red while its pulse is active: the model colour is blended toward
// MODE_WALKER_TINT_COLOR by a weight, the product of a fade curve (of the time since the fade began,
// at half speed; held at 0 while hit) and a pulse curve (of the cosine of the time since the pulse
// began, at 10 radians per second), each clamped to 0..1.
void ApplyModeWalkerTint(ModeWalker* self, void* camera, void* transform)
{
    Rgba4 color;
    u8 tint[4];
    *(u32*)tint = MODE_WALKER_TINT_COLOR;
    if (self->pulseActive) {
        f32 fade;
        if (self->walkerMode != MODE_WALKER_MODE_HIT) {
            fade = (g_gameClock.time - self->pulseFadeStart) * 0.5f;
        } else {
            fade = 0.0f;
        }
        f32 wave = Cosine((g_gameClock.time - self->pulseStartTime) * 10.0f);
        f32 fadeCurve = g_modeWalkerTintFadeCurve.x + fade * (g_modeWalkerTintFadeCurve.y + fade * g_modeWalkerTintFadeCurve.z);
        f32 fadeWeight = ClampHelper::Of(fadeCurve, g_unitRange.lo, g_unitRange.hi);
        f32 waveCurve = g_modeWalkerTintPulseCurve.x + wave * (g_modeWalkerTintPulseCurve.y + wave * g_modeWalkerTintPulseCurve.z);
        f32 waveWeight = ClampHelper::Of(waveCurve, g_unitRange.lo, g_unitRange.hi);
        f32 tintWeight = fadeWeight * waveWeight;
        f32 baseWeight = 1.0f - tintWeight;
        color.r = (u8)(baseWeight * g_defaultModelColor.r + tintWeight * tint[0]);
        color.g = (u8)(baseWeight * g_defaultModelColor.g + tintWeight * tint[1]);
        color.b = (u8)(baseWeight * g_defaultModelColor.b + tintWeight * tint[2]);
        color.a = g_defaultModelColor.a;
    } else {
        color = g_defaultModelColor.color;
    }
    SetObjectTreeRecordValue(self, *(u32*)&color);
    ApplyPlacedObjectTransform(self, (Camera*)camera, (ScaledTransform*)transform);
}

// Captures the path follower's pose and gives the aim part's world position as the pose's position.
void CaptureModeWalkerTarget(ModeWalker* self, void* pose)
{
    Vec4* position = &((ColliderPose*)pose)->position;
    CapturePathFollowerPose((PathFollower*)self, (ColliderPose*)pose);
    *position = self->aimPart->worldPos;
}

// Gives 1 (immune) unless the walker is ready, with no pulse running and the pad select flag not
// held.
s32 IsModeWalkerImmuneToHit(ModeWalker* self)
{
    if (self->walkerMode != MODE_WALKER_MODE_READY || self->pulseActive != 0 || IsPadSelectFlagHeld(self->world) != 0) return 1;
    return 0;
}

// Gives whether a pulse is running, which is how the walker shows it took the request.
s32 HasModeWalkerAcceptedRequest(ModeWalker* self) { return self->pulseActive != 0; }

// Finishes the hit as a switched collider and puts the walker back to ready.
void FinishModeWalker(ModeWalker* self)
{
    FinishSwitchedCollider(self);
    SetModeWalkerMode(self, MODE_WALKER_MODE_READY);
}

// The knockback's callback, which throws the player from the walker: the jump velocity that takes
// him to a fixed point of the walker's frame (300 behind, 200 up) over an apex of 150, a heading
// facing back along it, and PLAYER_SUBSTATE_KNOCKED_BACK.
void LaunchPlayerFromModeWalker(void* walker, void* playerObject)
{
    Player* player = (Player*)playerObject;
    Vec4 launchPoint;
    Vec4 velocity;

    TransformPointBetweenFrames((PlacedObject*)walker, 0, &g_modeWalkerLaunchPoint, &launchPoint);
    ComputeColliderJumpVelocity(player, (f32*)&launchPoint, (f32*)&velocity, g_modeWalkerLaunchApexHeight);
    player->desc02()->setVelocity(player, &velocity);
    f32 flightHeading = ArctangentOfRatio(velocity.y, velocity.x);
    player->heading = WrapAngle(flightHeading + 3.1415927f);
    TurnColliderTowardHeading(player);
    SetPlayerState(player, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
}

// The walker is hit (slot 76): refused when its slot 75 says so; starts the colour pulse while
// Sly has a lucky charm (HasLuckyCharm) and records the time. Without a charm it hands the player a
// knockback whose callback launches him from the walker; then it tells its listeners of the hit.
s32 ApplyHitToModeWalker(ModeWalker* self, HitRequest* request)
{
    HitRequestOrNotice message;

    if (self->desc05()->isImmuneToHit(self, request->kind)) {
        return 0;
    }
    // A lucky charm takes the hit: the walker pulses and only drops to MODE_WALKER_MODE_HIT (as it
    // does with no player)
    if (HasLuckyCharm()) {
        self->pulseActive = 1;
    }
    self->pulseStartTime = g_gameTime;
    if (HasLuckyCharm() != 0 || g_player == 0) {
        SetModeWalkerMode(self, MODE_WALKER_MODE_HIT);
    } else {
        // Without one the player falls off the walker and is knocked back, launched from its frame
        g_player->desc->addToParent(g_player);
        g_player->desc02()->copyFrameFrom(g_player, (PlacedObject*)self->playerFrameObject);
        ((BaseObject*)self->playerFrameObject)->desc->removeFromParent((BaseObject*)self->playerFrameObject);
        SetSwitchedColliderEnabled((SwitchedCollider*)g_player, 1);
        SetPlayerState(g_player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        ActivateSwitchedCollider((void*)g_player);
        SetModeWalkerMode(self, MODE_WALKER_MODE_THROWN);
        InitHitRequest(&message.request, HIT_KIND_KNOCKBACK, self);
        Player* receiver = g_player;
        message.request.onHit = (void (*)(void*, void*))LaunchPlayerFromModeWalker;
        receiver->desc05()->applyHit(receiver, &message.request);
    }
    // Tell the listeners of the hit
    message.notice.receiver = self;
    message.notice.source = request->source;
    self->desc->sendNotification(self, MODE_WALKER_HIT_NOTICE_NOTIFICATION, &message.notice);
    return 1;
}

// Notification handler: an event of its state walker's animation player opens or closes the window
// for Cross to recover from a hit (pressArmed); then the path follower's handler runs.
void HandleModeWalkerNotification(ModeWalker* self, s32 kind, MessageBody* message)
{
    if (kind == MODE_WALKER_ANIM_EVENT_NOTIFICATION) {
        StateWalker* walker = self->stateWalker;
        s32 sender = message->sourceId;
        if (walker != 0 && sender == (s32)walker->player) {
            switch (message->code) {
            case MODE_WALKER_EVENT_PRESS_WINDOW_OPEN:
                self->pressArmed = 1;
                break;
            case MODE_WALKER_EVENT_PRESS_WINDOW_CLOSE:
                self->pressArmed = 0;
                break;
            }
        }
    }
    HandlePathFollowerNotification(self, kind, (CountedNotice*)message);
}

// Gathers the contacts with parts of a set part mode into contactChainHead (UpdateModeWalkerObject
// handles them).
void ExtractModeWalkerContacts(ModeWalker* self)
{
    ExtractContactsByPartMode(self, (BodyContact**)&self->contactChainHead);
}

// Changes the walker's mode: leaving MODE_WALKER_MODE_HIT or _THROWN starts the tint's fade, the
// state walker heads for (or jumps to) the mode's key, and the pickup reach is on except when off,
// hit or thrown.
void SetModeWalkerMode(ModeWalker* self, s32 mode)
{
    s32 oldMode;

    if (mode == self->walkerMode) {
        return;
    }
    oldMode = self->walkerMode;
    // Leaving a hit or a throw (nested tests: one combined test, or comparing with the two modes,
    // lays the code out otherwise)
    if (oldMode < 4) {
        if (oldMode >= MODE_WALKER_MODE_HIT) {
            self->pulseFadeStart = g_gameClock.time;
        }
    }
    switch (mode) {
    case MODE_WALKER_MODE_OFF:
        SetStateWalkerTarget(self->stateWalker, MODE_WALKER_KEY_OFF);
        break;
    case MODE_WALKER_MODE_READY:
        SetStateWalkerTarget(self->stateWalker, MODE_WALKER_KEY_READY);
        break;
    case MODE_WALKER_MODE_HIT:
        TeleportStateWalker(self->stateWalker, MODE_WALKER_KEY_HIT);
        self->pulseFadeStart = MODE_WALKER_FLOAT_MAX;
        break;
    case MODE_WALKER_MODE_THROWN:
        TeleportStateWalker(self->stateWalker, MODE_WALKER_KEY_THROWN);
        self->pulseFadeStart = MODE_WALKER_FLOAT_MAX;
        break;
    }
    switch (mode) {
    case MODE_WALKER_MODE_OFF:
    case MODE_WALKER_MODE_HIT:
    case MODE_WALKER_MODE_THROWN:
        self->data.pickupReachActive = 0;
        break;
    default:
        self->data.pickupReachActive = 1;
        break;
    }
    self->walkerMode = mode;
    self->walkerModeTime = g_gameClock.time;
}

// Steers the reticle (each frame the walker is aimed, ControlModeWalker): of the aim spots at least
// 100 in front of the camera it picks the one nearest the reticle on screen, less its apparent
// radius (the current target counting half; a tie goes to the nearer), then moves the reticle by the
// stick at eased rates and eases its depth toward the chosen spot's, at least 1000.
void SteerWalkerAimAtNearestTarget(AimReticle* self, PadStick* pad)
{
    Vec4 screen;
    Vec4 best;
    f32 bestScore = MODE_WALKER_FLOAT_MAX;
    Vu0::Q(best) = Vu0::FromFloats(0.0f, 0.0f, 2000.0f);
    AimSpot* chosen = 0;
    // The aim spot in front of the camera nearest the reticle (the current one counts half)
    for (AimSpot* spot = (AimSpot*)g_aimSpotList.list.head; spot != 0; spot = *(AimSpot**)&spot->link) {
        GetObjectWorldPosition(spot, &screen);
        ProjectPointToCamera(g_camera, &screen, (f32*)&screen);
        if (screen.z < 100.0f) {
            continue;
        }
        f32 screenRadius = spot->radius / (screen.z * g_camera->projectionScaleX);
        u128 offset = Vu0::Sub(Vu0::Q(screen), Vu0::Q(self->aim));
        f32 minScore = 0.0001f;
        f32 score = Vu0::ToFloatMoved(Vu0::Sqrt(Vu0::DotXY(offset, offset))) - screenRadius;
        score = minScore >? score;
        if (spot == self->target) {
            score *= 0.5f;
        }
        if (score < bestScore || (score == bestScore && screen.z < best.z)) {
            Vu0::Q(best) = Vu0::Q(screen);
            bestScore = score;
            chosen = spot;
        }
    }
    // The stick moves the reticle at eased rates (Y inverted by the option); its depth eases
    // to the chosen spot's, at least 1000
    self->rateX = ApproachValueWithRamp(self->rateX, pad->x, g_gameClock.dt, (RampProfile*)g_walkerAimRateRamp, 0);
    f32 stickY = pad->y;
    if (g_saveData->optionFlags & GAME_OPTION_INVERT_TURRET) {
        stickY = -stickY;
    }
    self->rateY = ApproachValueWithRamp(self->rateY, stickY, g_gameClock.dt, (RampProfile*)g_walkerAimRateRamp, 0);
    self->aim[0] = ClampHelper::Of(self->aim[0] + g_gameClock.dt * self->rateX * g_walkerAimRateScale, -1.0f, 1.0f);
    self->aim[1] = ClampHelper::Of(self->aim[1] - g_gameClock.dt * self->rateY * g_walkerAimRateScale, -1.0f, 1.0f);
    f32 minDepth = 1000.0f;
    self->aim[2] = ApproachValueWithRamp(self->aim[2], minDepth >? best.z, g_gameClock.dt, (RampProfile*)g_walkerAimDistanceRamp, 0);
    self->target = chosen;
}

// Draws the reticle (each frame): its alpha eases toward 1 while menus and fades are clear and
// toward 0 otherwise (at once when the camera snaps); while visible it sends the icon's texture
// set-up and then a 48-pixel quad spun by the clock at the reticle's point on screen.
void DrawSpinningSpriteElement(AimReticle* self)
{
    Rgba4 color;
    Mat3 spin;
    Vec4 corner;
    if (self->icon == 0) {
        return;
    }
    // Fade in and out with the menus
    f32 targetAlpha = AreMenusAndFadeClear() != 0 ? 1.0f : 0.0f;
    if (g_camera->snapping != 0) {
        self->alphaScale = targetAlpha;
    } else {
        self->alphaScale = ApproachValueWithRamp(self->alphaScale, targetAlpha, g_frameStep, (RampProfile*)g_walkerAlphaRamp, 0);
    }
    if (self->alphaScale == 0.0f) {
        return;
    }
    // The icon's packet after its GIF tag quadword
    AppendPacketQuadwords(&g_gsPacketWriter, ((SpriteIcon*)self->icon)->packets->count - 1, ((SpriteIcon*)self->icon)->packets->data + 0x10);
    // The icon's quad, spun by the clock, at the reticle's point on screen
    BeginGifTag(&g_gsPacketWriter, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&g_gsPacketWriter, GS_TEST_1, RETICLE_TEST);
    *(u32*)&color = RETICLE_OPAQUE_WHITE;
    BuildAxisAngleMatrix(&g_unitZVector, g_gameTime * g_walkerSpinRate, &spin);
    BeginGifTag(&g_gsPacketWriter, RETICLE_PRIM, 3, GIF_REGS3(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2));
    color.a = (u8)(s32)(self->alphaScale * (f32)color.a);
    for (u32 i = 0; i < 4; i++) {
        f32 centerX = self->aim[0] * RETICLE_HALF_WIDTH + RETICLE_HALF_WIDTH;
        f32 centerY = self->aim[1] * -RETICLE_HALF_HEIGHT + RETICLE_HALF_HEIGHT;
        Vu0::Q(corner) = Vu0::Rotate(spin, Vu0::Q(g_walkerQuadCorners[i * 4]));
        corner.x = corner.x + centerX;
        corner.y = corner.y + centerY;
        AddGifStEntry(&g_gsPacketWriter, g_walkerQuadTexCoords[i * 2], g_walkerQuadTexCoords[i * 2 + 1], 1.0f);
        AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)&color);
        // The left edge in a variable of its own (written inline the code differs)
        f32 left = RETICLE_GS_LEFT;
        s32 gsX = (s32)((corner.x + left) * RETICLE_GS_SUBPIXELS);
        s32 gsY = (s32)((corner.y * RETICLE_LINE_SCALE + RETICLE_GS_TOP) * RETICLE_GS_SUBPIXELS);
        AddGifXyzfEntry(&g_gsPacketWriter, gsX, gsY, 0, 0);
    }
}
