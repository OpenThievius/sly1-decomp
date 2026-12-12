// SPDX-License-Identifier: CC0-1.0
// The file from 0x180EB0 to 0x182470 (its .rodata from 0x24B164, its .data from 0x2640B0): class
// 0x72's three list methods (the perch curve), the turret van (class 0x1A: the Cooper Van with its roof turret in
// A Hazardous Path [inference]; TurretVan in switched_collider.h gives the evidence) and its
// spinning sprite element, the reticle. It
// ends where the path-speed collider begins (path_speed_collider.cpp), a cut by role only, which
// that file's head explains. One file between an exact edge and a chosen one; it could be
// several (the perch curve's methods have no role in common with the van). Its name is ours, after
// the class's former name, TurretVan, which holds most of its code.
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
#include "functions/explosive_hat.h"
#include "functions/placed_object.h"
#include "functions/player.h"
#include "functions/object_list.h"
#include "functions/packet_writer.h"
#include "functions/state_walker.h"
#include "functions/switched_collider.h"
#include "functions/turning_collider.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/world.h"
#include "functions/zone_collider.h"
#include "functions/anim_record.h"
#include "functions/heap.h"
#include "math_constants.h"
#include "screen_to_gs.h"

// A pad record's stick and buttons (PadRecord's 0x40, 0x44, 0xA8 and 0xAA: pad_record.h's ranges
// clash with this file's view of g_unitRange).
struct PadStick {
    u8 pad00[0x40];
    f32 x;                  // 0x40
    f32 y;                  // 0x44
    u8 pad48[0xA8 - 0x48];
    u16 held;               // 0xA8: ControlTurretVan tests PAD_BUTTON_SQUARE
    u16 pressed;            // 0xAA: ControlTurretVan tests and clears PAD_BUTTON_CROSS
};

struct SpritePackets {
    s32 count;
    u8* data;               // the quadwords, a GIF tag first
};

struct SpriteIcon {
    u8 pad00[0x1C];
    SpritePackets* packets;     // 0x1C
};

// [inference: the van's roof turret Sly rides; its reticle's Up follows GAME_OPTION_INVERT_TURRET]

// TurretVan::walkerMode (SetTurretVanMode).
enum TurretVanMode {
    TURRET_VAN_MODE_OFF = 0,       // parked: the pickup reach is off
    TURRET_VAN_MODE_READY = 1,     // ridden and aiming: Square fires, hits are taken
    TURRET_VAN_MODE_HIT = 2,       // a lucky charm took a hit: it shakes until Cross in the window or the clip ends
    TURRET_VAN_MODE_THROWN = 3,    // hit without a charm: the player is thrown off
};

// The keys of the walker's state walker, and the events of their clips.
enum TurretVanKey {
    TURRET_VAN_KEY_OFF = 0x35E,
    TURRET_VAN_KEY_READY = 0x35F,
    TURRET_VAN_KEY_FIRE = 0x360,           // while Square is held
    TURRET_VAN_KEY_HIT = 0x361,
    TURRET_VAN_KEY_THROWN = 0x362,
    TURRET_VAN_EVENT_PRESS_WINDOW_OPEN = 0x15E,    // pressArmed set: Cross now recovers from a hit
    TURRET_VAN_EVENT_PRESS_WINDOW_CLOSE = 0x15F,   // pressArmed cleared
};
#define TURRET_VAN_FIRE_BUTTON PAD_BUTTON_SQUARE
#define TURRET_VAN_RECOVER_BUTTON PAD_BUTTON_CROSS
#define TURRET_VAN_RETICLE_ICON 0x36A              // the reticle's animation record

#define RETICLE_PRIM (GS_PRIM_TRIANGLE_STRIP | GS_PRIM_GOURAUD | GS_PRIM_TEXTURED | GS_PRIM_BLEND)
#define RETICLE_TEST GS_TEST(0, 0, 0, 0, 0, 0, 1, GS_ZTEST_ALWAYS)
#define RETICLE_OPAQUE_WHITE 0x80FFFFFF
#define TURRET_VAN_TINT_COLOR 0x800000A0       // the pulse's red (bytes r, g, b, a)

extern u8 g_turretVanScreenPoint[];
extern f32 g_frameStep;

void SetTurretVanMode(TurretVan* self, s32 n);
void ThrowPlayerFromTurretVan(void* walker, void* player);
void SteerTurretVanReticle(AimReticle* self, PadStick* pad);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
extern "C" f32 Cosine(f32 x);

// The file's .data, 0x2640B0 to 0x264230: the walker's links and tuning values. Objects of eight
// bytes or more sit on 8, so the words after g_turretVanRecoverPressWindow, g_turretVanRotationSpring
// and g_turretVanThrowApexHeight are padding, and the three vectors at 0x264160 are on 16 (Vec4).
ObjectLink g_turretVanLinks[10] = {
    { 0, 0x35D, 0xBB8 }, { 4, 0x363, 0xBC0 }, { 4, 0x364, 0xBC4 }, { 4, 0x60, 0xBCC }, { 4, 0x365, 0xBC8 },
    { 2, 0x161, 0x588 }, { 2, 0x162, 0x58C }, { 2, 0x163, 0x590 }, { 4, 0x160, 0x584 }, { 7, 0x366, 0xC08 }
};
f32 g_turretVanRecoverPressWindow = 0.150000006f;
f32 g_turretVanRotationRamp[3] = { 30.0f, 0.0f, 0.5f };
f32 g_turretVanAimShare = 0.5f;
f32 g_turretVanSpringRampCurve[4] = { 0.0f, 2.0f, 0.0f, 0.0f };
f32 g_turretVanPositionSpring = 6.0f;
f32 g_turretVanRotationSpring = 3.0f;
Vec4 g_turretVanTintFadeCurve = { 1.0f, 0.0f, -0.75f, 0.0f };
Vec4 g_turretVanTintPulseCurve = { 0.699999988f, 0.300000012f, 0.0f, 0.0f };
Vec4 g_turretVanThrowPoint = { -300.0f, 0.0f, 200.0f, 0.0f };
f32 g_turretVanThrowApexHeight = 150.0f;
f32 g_turretVanAimRateRamp[3] = { 20.0f, 0.0f, 0.100000001f };
f32 g_turretVanAimRateScale = 1.5f;
f32 g_turretVanAimDistanceRamp[4] = { 5000.0f, 500.0f, 0.150000006f, 0.0f };
f32 g_turretVanReticleAlphaRamp[3] = { 5.0f, 0.0f, 0.100000001f };
f32 g_turretVanReticleSpinRate = 3.0f;
f32 g_turretVanReticleTexCoords[10] = { 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
f32 g_turretVanReticleCorners[16] = { 24.0f, -24.0f, 0.0f, 0.0f, 24.0f, 24.0f, 0.0f, 0.0f, -24.0f, -24.0f, 0.0f, 0.0f, -24.0f, 24.0f, 0.0f, 0.0f };

// Registers the perch curve and appends it to the world's perch curves (+0x1C9C).
void RegisterPerchCurve(PerchCurve* self)
{
    RegisterObject(self);
    AppendToList(&self->world->perchCurves, self);
}

// Unregisters the perch curve and removes it from the world's perch curves.
void UnregisterPerchCurve(PerchCurve* self)
{
    UnregisterObject(self);
    RemoveFromList(&self->world->perchCurves, self);
}

// Copies the perch curve's data from src but keeps its own list link.
void CopyPerchCurve(PerchCurve* self, PerchCurve* src)
{
    PathCurveObjectLink saved = self->link;
    CopyObjectData(self, src);
    self->link = saved;
}

// Initializes the path follower and sets the pulse start time to -10 s (long ago).
void InitTurretVan(TurretVan* self)
{
    InitPathFollower(self);
    self->pulseStartTime = -10.0f;
}

// Start of the turret van: starts the path follower, resolves its links, creates its state walker,
// hangs the follow part on a matrix attachment and notes its offset in the aim part's frame, enters
// TURRET_VAN_MODE_READY, and gives the reticle its icon with zero alpha.
void StartTurretVan(TurretVan* self)
{
    StartPathFollower(self);
    ResolveObjectLinks(self, 0xA, g_turretVanLinks);
    self->stateWalker = (StateWalker*)CreateStateWalker(self->stateGraph, self, -1, 0);
    AddMatrixAttachment(self->followPart, 5, (Attachment**)&self->followAttachment);
    self->followAttachment->positionMode = 9;
    self->followAttachment->rotationMode = 9;
    self->followPart->desc02()->chooseActiveAttachments(self->followPart);
    TransformPointBetweenFrames(0, self->aimPart, &self->followPart->worldPos, &self->followOffset);
    SetTurretVanMode(self, TURRET_VAN_MODE_READY);
    self->paceChangeTime = F32_MAX;
    AimReticle* reticle = &g_spinningSpriteElement;
    ((F32P*)&reticle->alphaScale)->v = 0.0f;
    reticle->icon = FindAnimRecord(TURRET_VAN_RETICLE_ICON);
}

// Per-frame control of the turret van: when ready, holding Square sends its state walker to the
// fire key and releasing it back; after a charm hit, Cross pressed while the clip's window is open
// recovers early. While on the ready or fire key it steers the reticle (with a blank pad while hit)
// and turns its parts toward it.
void ControlTurretVan(TurretVan* self, PadStick* pad, f32 dt)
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
    case TURRET_VAN_MODE_READY:
        if ((pad->held & TURRET_VAN_FIRE_BUTTON) != 0) {
            SetStateWalkerTarget(self->stateWalker, TURRET_VAN_KEY_FIRE);
        } else {
            SetStateWalkerTarget(self->stateWalker, TURRET_VAN_KEY_READY);
        }
        break;
    case TURRET_VAN_MODE_HIT:
        if (currentKey == TURRET_VAN_KEY_READY) {
            self->desc05()->finishHit(self);
        } else {
            if ((pad->pressed & TURRET_VAN_RECOVER_BUTTON) != 0) {
                ClearPadPressedBits((PadRecord*)pad, TURRET_VAN_RECOVER_BUTTON);
                self->buttonPressTime = g_gameTime;
            }
            if (self->pressArmed != 0 && g_gameTime - self->buttonPressTime < g_turretVanRecoverPressWindow) {
                self->desc05()->finishHit(self);
                TeleportStateWalker(self->stateWalker, TURRET_VAN_KEY_READY);
                GetStateWalkerCurrentKey(self->stateWalker, &currentKey);
                GetStateWalkerTargetKey(self->stateWalker, &targetKey);
            }
        }
        break;
    }
    // On the ready or fire key (an unsigned compare), not on the way elsewhere
    if ((u32)(currentKey - TURRET_VAN_KEY_READY) < 2) {
        if (targetKey == -1 || targetKey == TURRET_VAN_KEY_READY || targetKey == TURRET_VAN_KEY_FIRE) {
            if (self->walkerMode == TURRET_VAN_MODE_HIT) {
                pad = (PadStick*)&g_blankPadRecord;
            }
            SteerTurretVanReticle(&g_spinningSpriteElement, pad);
            // Turn the side part upright, square to the camera's view
            Vu0::Q(rot.r[2]) = Vu0::Q(self->worldRot.r[2]);
            u128 side = Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(rot.r[2]), Vu0::Q(g_camera->rotation)), Vu0::Q(self->worldRot.r[1]));
            Vu0::Q(rot.r[1]) = side;
            Vu0::Q(rot.r[0]) = Vu0::Cross(side, Vu0::Q(rot.r[2]));
            TransformRotationBetweenFrames(0, (PlacedObject*)(self->sidePart->parent), &rot, &rot);
            ApproachRotationWithRamp(&self->sidePart->rot, &rot, (RampProfile*)g_turretVanRotationRamp, dt, &rot, 0);
            self->sidePart->desc02()->setRotation(self->sidePart, &rot);
            // Point the aim part at the reticle's place in the world
            UnprojectCameraPoint(g_camera, (f32*)g_turretVanScreenPoint, &aimPoint);
            Vu0::Q(offset) = Vu0::Sub(Vu0::Q(aimPoint), Vu0::Q(self->aimPart->worldPos));
            BuildBasisFromXAndZHint(&offset, &g_unitZVector, &rot);
            TransformRotationBetweenFrames(0, (PlacedObject*)(self->aimPart->parent), &rot, &rot);
            self->aimPart->desc02()->setRotation(self->aimPart, &rot);
            // The follow part takes a share of the aim's turn and of its offset
            u128 restOffset = Vu0::Q(self->followOffset);
            u128 turnedOffset = Vu0::RotateUntied(rot, restOffset);
            Vu0::Q(offset) = Vu0::MulX(Vu0::Sub(turnedOffset, restOffset), Vu0::ScalarAt(g_turretVanAimShare));
            Mat3 turn;
            Vec4 axis;
            TransformDirectionBetweenFrames((PlacedObject*)self->aimPart->parent, (PlacedObject*)self->followPart->parent, &offset, &self->followAttachment->pos);
            MultiplyTransposedByMatrix3x3(&self->aimPart->initialRot, &rot, &turn);
            TransformRotationBetweenFrames((PlacedObject*)self->aimPart->parent, (PlacedObject*)self->followPart->parent, &turn, &turn);
            MatrixToAxisAngle(&turn, &angle, &axis);
            BuildAxisAngleMatrix(&axis, g_turretVanAimShare * angle, &self->followAttachment->rot);
            ResetRootRestFrames(self);
        }
    }
}

// Per-frame update of the turret van: updates it as a path follower, then hands each part it
// touched of part mode 1 or 4 a knockback, offered up that part's owner chain (slot 71, prepareHit)
// until one takes it, and applies the request to itself. Then it eases the follow part's springs in
// after a pulse and ends a pulse 2 s into its fade.
void UpdateTurretVan(TurretVan* self, f32 dt)
{
    HitRequest request;
    UpdatePathFollower(self, dt);
    if (self->contactChainHead != 0) {
        BodyContact* contact = self->contactChainHead;
        do {
            s32 selfIsSecond = (contact->end[0].body != self);
            Collider* part = contact->end[1 - selfIsSecond].part;
            while (part != 0 && part->partMode == 0) part = (Collider*)part->parent;
            if (part != 0 && (part->partMode == 1 || part->partMode == 4)) {
                InitHitRequest(&request, HIT_KIND_KNOCKBACK, part);
                while (part != 0) {
                    if (part->desc03()->prepareHit(part, contact, &request) != 0) break;
                    part = (Collider*)part->parent;
                }
                ((SwitchedColliderDescriptor*)self->desc)->applyHit(self, &request);
            }
            contact = contact->next;
        } while (contact != 0);
        FreePooledContactChain((World*)self->world, self->contactChainHead);
        self->contactChainHead = 0;
    }
    // The follow part's springs ramp up along a curve of the time since the pulse began
    f32 sincePulse = g_gameClock.time - self->pulseStartTime;
    f32 ramp = g_turretVanSpringRampCurve[0] + sincePulse * (g_turretVanSpringRampCurve[1] + sincePulse * g_turretVanSpringRampCurve[2]);
    f32 springScale = g_unitRange.Limit(ramp);
    SetScaledPositionSpring(self->followPart, springScale * g_turretVanPositionSpring);
    SetScaledRotationSpring(self->followPart, springScale * g_turretVanRotationSpring);
    if (self->pulseActive != 0 && self->walkerMode != TURRET_VAN_MODE_HIT && g_gameClock.time - self->pulseFadeStart > 2.0f) self->pulseActive = 0;
}

// Sets a matrix from three rows.
static inline void SetMatrixRows(Mat3& m, const s128& a, const s128& b, const s128& c)
{
    Vu0::Q(m.r[0]) = (u128)a;
    Vu0::Q(m.r[1]) = (u128)b;
    Vu0::Q(m.r[2]) = (u128)c;
}

// Recomputes the walker's frame after it moved: updates the path follower frame and, when it rides
// a path and has a frame object, places that object at the path's point for the walker's time,
// turned by the walker's and its own rest rotations and by a basis along the path's direction.
void RecomputeTurretVan(TurretVan* self)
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
        MultiplyTransposedByMatrix3x3(&self->initialRot, &self->pathFrameObject->initialRot, &restRot);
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
void HandleTurretVanActivation(TurretVan* self, void* active)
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

// Draw hook that tints the walker red while its pulse is active: the model color is blended toward
// TURRET_VAN_TINT_COLOR by a weight, the product of a fade curve (of the time since the fade began,
// at half speed; held at 0 while hit) and a pulse curve (of the cosine of the time since the pulse
// began, at 10 radians per second), each clamped to 0..1.
void ApplyTurretVanTint(TurretVan* self, void* camera, void* transform)
{
    Rgba4 color;
    u8 tint[4];
    *(u32*)tint = TURRET_VAN_TINT_COLOR;
    if (self->pulseActive) {
        f32 fade;
        if (self->walkerMode != TURRET_VAN_MODE_HIT) {
            fade = (g_gameClock.time - self->pulseFadeStart) * 0.5f;
        } else {
            fade = 0.0f;
        }
        f32 wave = Cosine((g_gameClock.time - self->pulseStartTime) * 10.0f);
        f32 fadeCurve = g_turretVanTintFadeCurve.x + fade * (g_turretVanTintFadeCurve.y + fade * g_turretVanTintFadeCurve.z);
        f32 fadeWeight = ClampHelper::Of(fadeCurve, g_unitRange.lo, g_unitRange.hi);
        f32 waveCurve = g_turretVanTintPulseCurve.x + wave * (g_turretVanTintPulseCurve.y + wave * g_turretVanTintPulseCurve.z);
        f32 waveWeight = ClampHelper::Of(waveCurve, g_unitRange.lo, g_unitRange.hi);
        f32 tintWeight = fadeWeight * waveWeight;
        f32 baseWeight = 1.0f - tintWeight;
        color.r = (u8)(baseWeight * g_defaultOutlineColor.r + tintWeight * tint[0]);
        color.g = (u8)(baseWeight * g_defaultOutlineColor.g + tintWeight * tint[1]);
        color.b = (u8)(baseWeight * g_defaultOutlineColor.b + tintWeight * tint[2]);
        color.a = g_defaultOutlineColor.a;
    } else {
        color = g_defaultOutlineColor.color;
    }
    SetObjectTreeRecordValue(self, *(u32*)&color);
    ApplyPlacedObjectTransform(self, (Camera*)camera, (ScaledTransform*)transform);
}

// Captures the path follower's pose and gives the aim part's world position as the pose's position.
void CaptureTurretVanTarget(TurretVan* self, void* pose)
{
    Vec4* position = &((ColliderPose*)pose)->position;
    CapturePathFollowerPose((PathFollower*)self, (ColliderPose*)pose);
    *position = self->aimPart->worldPos;
}

// Gives 1 (immune) unless the walker is ready, with no pulse running and the pad select flag not
// held.
s32 IsTurretVanImmuneToHit(TurretVan* self)
{
    if (self->walkerMode != TURRET_VAN_MODE_READY || self->pulseActive != 0 || IsPadSelectFlagHeld(self->world) != 0) return 1;
    return 0;
}

// Gives whether a pulse is running, which is how the walker shows it took the request.
s32 HasTurretVanAcceptedHit(TurretVan* self) { return self->pulseActive != 0; }

// Finishes the hit as a switched collider and puts the walker back to ready.
void FinishTurretVanHit(TurretVan* self)
{
    FinishSwitchedCollider(self);
    SetTurretVanMode(self, TURRET_VAN_MODE_READY);
}

// The knockback's callback, which throws the player from the walker: the jump velocity that takes
// him to a fixed point of the walker's frame (300 behind, 200 up) over an apex of 150, a heading
// facing back along it, and PLAYER_SUBSTATE_KNOCKED_BACK.
void ThrowPlayerFromTurretVan(void* walker, void* playerObject)
{
    Player* player = (Player*)playerObject;
    Vec4 launchPoint;
    Vec4 velocity;

    TransformPointBetweenFrames((PlacedObject*)walker, 0, &g_turretVanThrowPoint, &launchPoint);
    ComputeColliderJumpVelocity(player, (f32*)&launchPoint, (f32*)&velocity, g_turretVanThrowApexHeight);
    player->desc02()->setVelocity(player, &velocity);
    f32 flightHeading = ArctangentOfRatio(velocity.y, velocity.x);
    player->heading = WrapAngle(flightHeading + PI);
    TurnColliderTowardHeading(player);
    SetPlayerState(player, PLAYER_STATE_HURT, PLAYER_SUBSTATE_KNOCKED_BACK);
}

// The walker is hit (slot 76): refused when its slot 75 says so; starts the color pulse while
// Sly has a lucky charm (HasLuckyCharm) and records the time. Without a charm it hands the player a
// knockback whose callback launches him from the walker; then it tells its listeners of the hit.
s32 ApplyHitToTurretVan(TurretVan* self, HitRequest* request)
{
    HitRequestOrNotice message;

    if (self->desc05()->isImmuneToHit(self, request->kind)) {
        return 0;
    }
    // A lucky charm takes the hit: the walker pulses and only drops to TURRET_VAN_MODE_HIT (as it
    // does with no player)
    if (HasLuckyCharm()) {
        self->pulseActive = 1;
    }
    self->pulseStartTime = g_gameTime;
    if (HasLuckyCharm() != 0 || g_player == 0) {
        SetTurretVanMode(self, TURRET_VAN_MODE_HIT);
    } else {
        // Without one the player falls off the walker and is knocked back, launched from its frame
        g_player->desc->addToParent(g_player);
        g_player->desc02()->copyFrameFrom(g_player, self->playerFrameObject);
        self->playerFrameObject->desc->removeFromParent(self->playerFrameObject);
        SetSwitchedColliderEnabled((SwitchedCollider*)g_player, 1);
        SetPlayerState(g_player, PLAYER_STATE_AIR, PLAYER_SUBSTATE_FALL);
        ActivateSwitchedCollider((void*)g_player);
        SetTurretVanMode(self, TURRET_VAN_MODE_THROWN);
        InitHitRequest(&message.request, HIT_KIND_KNOCKBACK, self);
        Player* receiver = g_player;
        message.request.onHit = (void (*)(void*, void*))ThrowPlayerFromTurretVan;
        receiver->desc05()->applyHit(receiver, &message.request);
    }
    // Tell the listeners of the hit
    message.notice.receiver = self;
    message.notice.source = request->source;
    self->desc->sendNotification(self, OBJECT_NOTIFY_HIT, &message.notice);
    return 1;
}

// Notification handler: an event of its state walker's animation player opens or closes the window
// for Cross to recover from a hit (pressArmed); then the path follower's handler runs.
void HandleTurretVanNotification(TurretVan* self, s32 kind, MessageBody* message)
{
    if (kind == OBJECT_NOTIFY_ANIMATION_MARKER) {
        StateWalker* walker = self->stateWalker;
        s32 sender = message->sourceId;
        if (walker != 0 && sender == (s32)walker->player) {
            switch (message->code) {
            case TURRET_VAN_EVENT_PRESS_WINDOW_OPEN:
                self->pressArmed = 1;
                break;
            case TURRET_VAN_EVENT_PRESS_WINDOW_CLOSE:
                self->pressArmed = 0;
                break;
            }
        }
    }
    HandlePathFollowerNotification(self, kind, (CountedNotice*)message);
}

// Gathers the contacts with parts of a set part mode into contactChainHead (UpdateTurretVan
// handles them).
void ExtractTurretVanContacts(TurretVan* self)
{
    ExtractContactsByPartMode(self, &self->contactChainHead);
}

// Changes the walker's mode: leaving TURRET_VAN_MODE_HIT or _THROWN starts the tint's fade, the
// state walker heads for (or jumps to) the mode's key, and the pickup reach is on except when off,
// hit or thrown.
void SetTurretVanMode(TurretVan* self, s32 mode)
{
    s32 oldMode;

    if (mode == self->walkerMode) {
        return;
    }
    oldMode = self->walkerMode;
    // Leaving a hit or a throw
    if (oldMode < 4) {
        if (oldMode >= TURRET_VAN_MODE_HIT) {
            self->pulseFadeStart = g_gameClock.time;
        }
    }
    switch (mode) {
    case TURRET_VAN_MODE_OFF:
        SetStateWalkerTarget(self->stateWalker, TURRET_VAN_KEY_OFF);
        break;
    case TURRET_VAN_MODE_READY:
        SetStateWalkerTarget(self->stateWalker, TURRET_VAN_KEY_READY);
        break;
    case TURRET_VAN_MODE_HIT:
        TeleportStateWalker(self->stateWalker, TURRET_VAN_KEY_HIT);
        self->pulseFadeStart = F32_MAX;
        break;
    case TURRET_VAN_MODE_THROWN:
        TeleportStateWalker(self->stateWalker, TURRET_VAN_KEY_THROWN);
        self->pulseFadeStart = F32_MAX;
        break;
    }
    switch (mode) {
    case TURRET_VAN_MODE_OFF:
    case TURRET_VAN_MODE_HIT:
    case TURRET_VAN_MODE_THROWN:
        self->data.pickupReachActive = 0;
        break;
    default:
        self->data.pickupReachActive = 1;
        break;
    }
    self->walkerMode = mode;
    self->walkerModeTime = g_gameClock.time;
}

// Steers the reticle (each frame the walker is aimed, ControlTurretVan): of the aim spots at least
// 100 in front of the camera it picks the one nearest the reticle on screen, less its apparent
// radius (the current target counting half; a tie goes to the nearer), then moves the reticle by the
// stick at eased rates and eases its depth toward the chosen spot's, at least 1000.
void SteerTurretVanReticle(AimReticle* self, PadStick* pad)
{
    Vec4 screen;
    Vec4 best;
    f32 bestScore = F32_MAX;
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
    self->rateX = ApproachValueWithRamp(self->rateX, pad->x, g_gameClock.dt, (RampProfile*)g_turretVanAimRateRamp, 0);
    f32 stickY = pad->y;
    if (g_saveData->optionFlags & GAME_OPTION_INVERT_TURRET) {
        stickY = -stickY;
    }
    self->rateY = ApproachValueWithRamp(self->rateY, stickY, g_gameClock.dt, (RampProfile*)g_turretVanAimRateRamp, 0);
    self->aim[0] = ClampHelper::Of(self->aim[0] + g_gameClock.dt * self->rateX * g_turretVanAimRateScale, -1.0f, 1.0f);
    self->aim[1] = ClampHelper::Of(self->aim[1] - g_gameClock.dt * self->rateY * g_turretVanAimRateScale, -1.0f, 1.0f);
    f32 minDepth = 1000.0f;
    self->aim[2] = ApproachValueWithRamp(self->aim[2], minDepth >? best.z, g_gameClock.dt, (RampProfile*)g_turretVanAimDistanceRamp, 0);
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
        self->alphaScale = ApproachValueWithRamp(self->alphaScale, targetAlpha, g_frameStep, (RampProfile*)g_turretVanReticleAlphaRamp, 0);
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
    BuildAxisAngleMatrix(&g_unitZVector, g_gameTime * g_turretVanReticleSpinRate, &spin);
    BeginGifTag(&g_gsPacketWriter, RETICLE_PRIM, 3, GIF_REGS3(GIF_REG_ST, GIF_REG_RGBAQ, GIF_REG_XYZF2));
    color.a = (u8)(s32)(self->alphaScale * (f32)color.a);
    for (u32 i = 0; i < 4; i++) {
        f32 centerX = self->aim[0] * SCREEN_CENTER_X + SCREEN_CENTER_X;
        f32 centerY = self->aim[1] * -SCREEN_CENTER_Y + SCREEN_CENTER_Y;
        Vu0::Q(corner) = Vu0::Rotate(spin, Vu0::Q(g_turretVanReticleCorners[i * 4]));
        corner.x = corner.x + centerX;
        corner.y = corner.y + centerY;
        AddGifStEntry(&g_gsPacketWriter, g_turretVanReticleTexCoords[i * 2], g_turretVanReticleTexCoords[i * 2 + 1], 1.0f);
        AddGifRgbaEntry(&g_gsPacketWriter, *(u32*)&color);
        f32 left = GS_FIELD_LEFT;
        s32 gsX = (s32)((corner.x + left) * GS_SUBPIXELS);
        s32 gsY = (s32)((corner.y * GS_LINES_PER_UNIT + GS_FIELD_TOP) * GS_SUBPIXELS);
        AddGifXyzfEntry(&g_gsPacketWriter, gsX, gsY, 0, 0);
    }
}
