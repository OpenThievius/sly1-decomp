// SPDX-License-Identifier: CC0-1.0
// The camera's controllers, 0x149398 to 0x14ABD0 (its .rodata from 0x249EA0, its .data from
// 0x261BF0): the base controller and its value stack, and the target, frame and value
// controllers (their method tables g_cameraControllerMethods to g_valueCameraControllerMethods). Its .rodata (UpdateTargetCameraController's
// constants and two jump tables, 0x249EA0 to 0x249EE4) is followed by 12 bytes of zeros and
// UpdateChickenFleeGoal's FLT_MAX on 16 at 0x249EF0, the .rodata of chicken_hunt.cpp, so a file ends
// between UpdateTargetCameraController and UpdateChickenFleeGoal. Any function start from 0x14A7B8 to 0x14B6A8 links to
// the same bytes: the functions between read no .rodata or .data of either file, their code is
// on 8 as every file's is, and the one .bss they use, g_chickenCounter, can be a file's whole .bss (a
// file of words aligns its .bss to 4). Built whole, the cuts at 0x14A7B8, 0x14A888, 0x14ABD0,
// 0x14B608 and 0x14B6A8 all printed MATCH (docs/AGENT_WORKFLOW.md, "Finding and proving a
// file"). The functions between are now three files cut by role only (item_column.cpp,
// symmetric_solve.cpp, agent_registration.cpp); this one ends at 0x14ABD0, where the item column, a
// screen element, begins. The name is ours, after its role.
#include "common.h"
#include "placed_object.h"
#include "game_clock.h"
#include "player_state.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "pickup.h"
#include "world.h"
#include "camera.h"
#include "game_progress.h"
#include "effect.h"
#include "screen_element.h"
#include "font.h"
#include "chicken_hunt.h"
#include "pooled_object.h"
#include "masked_collider.h"
#include "object_link.h"
#include "assist_controller.h"
#include "shapes.h"
#include "object_pool.h"
#include "hit_request.h"
#include "vu0.h"
#include "scope_marker.h"
#include "mul_rotation.h"
#include "pad_record.h"
#include "ramp_profile.h"
#include "globals.h"
#include "id_linked_object.h"
#include "lookup_object.h"
#include "functions/agent.h"
#include "functions/camera.h"
#include "functions/iop_commands.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/sound_system.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"
#include "sin_cos_pair.h"

#include "playing_sound.h"
#include "math_constants.h"

// The modes of the target camera controller, the value on top of its stack (PeekStackValue).
enum TargetCameraMode {
    TARGET_CAMERA_MODE_FREE_LOOK = 0,   // the sticks turn the view and the right stick's y zooms
    TARGET_CAMERA_MODE_KEEP_IN_VIEW = 1, // the sticks turn the view; the zoom keeps the kept object in view
    TARGET_CAMERA_MODE_AIM = 2,         // aim from the active collider within its ranges, zoom as mode 1
    TARGET_CAMERA_MODE_LOOK_AT = 3,     // look at D_002704F4, zoom to D_002704F8
    TARGET_CAMERA_MODE_CLOSE_UP = 4,    // a close-up of a held item's arc speaker
};

// The two looping sound effects of the target camera (StartCameraSounds) and how they carry.
#define CAMERA_SOUND_ZOOM 0x71          // heard while the zoom moves
#define CAMERA_SOUND_SECOND 0x70
#define CAMERA_SOUND_FAR_RANGE 3000.0f
#define CAMERA_SOUND_NEAR_RANGE 300.0f
// The fade StopSoundRecord gives the second sound at deactivation.
#define CAMERA_SOUND_SECOND_FADE 500

// The near distance the target camera sets while it runs (and recognises as its own at the end).
#define TARGET_CAMERA_NEAR_DISTANCE 49.0f
// How close two zooms count as equal before the camera's zoom is snapped.
#define CAMERA_ZOOM_EPSILON 0.0001f

extern void* D_002704F4;
extern f32 D_002704F8;
extern s32 D_00270518;

extern "C" f32 Arctangent(f32 x);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

f32 g_cameraStartPitch = 0.0f;
f32 g_cameraPlacementEase = 0.300000012f;
f32 g_cameraTargetHeight = 7e+01f;
f32 g_cameraPitchMin = -1.0f;
// The upper bound of the tilt, a float of its own: UpdateTargetCameraController reads it as a scalar (the alias
// rule, docs/TOOLCHAIN.md). The 16-aligned offsets after it pad it to 0x261C10.
f32 g_cameraPitchMax = 1.0f;
Vec4 g_cameraEyeOffset = { -150.0f, 0.0f, 0.0f, 0.0f };
Vec4 g_cameraEyeOffsetSubState22 = { -25.0f, 0.0f, 0.0f, 0.0f };
f32 g_cameraStickSpeedCurve[4] = { 2.0f, 0.0f, -1.0f, 0.0f };
f32 g_cameraZoomRampFar[4] = { 0.200000003f, 0.0f, 0.5f, 1.0f };
f32 g_cameraZoomRampNear[4] = { 0.25f, 0.0f, 0.75f, 2.25f };
f32 g_cameraZoomSpeedDecayRamp[4] = { 10.0f, 0.0f, 0.100000001f, 0.0f };
f32 g_cameraZoomFractionRamp[4] = { 1.0f, 0.400000006f, 1.5f, 0.0f };
f32 g_cameraTurnSpeedDecayRamp[3] = { 5.0f, 0.0f, 0.5f };
f32 g_cameraAimPushSpeed = 24.0f;

// Sets the camera the controller works for.
void SetCameraControllerOwner(CameraController* self, Camera* owner)
{
    self->owner = owner;
}

// True when this controller is the top of the camera's controller stack.
s32 IsTopCameraController(CameraController* self)
{
    return self->owner->stack[0].ctl == self;
}

// Sets the controller's value word.
void SetCameraControllerValue(CameraController* self, s32 value)
{
    self->value = value;
}

// Does nothing: a controller with no per-frame update.
void UpdateIdleCameraController(CameraController* self, u8* eye, u8* tail, f32 dt)
{
}

// Gives the point the camera looks at: the anchor object's position if there is one, else the
// active switched collider's position raised by a fixed height, else the camera's own point.
Quad16 GetCameraControllerTargetPoint(TargetCameraController* self)
{
    Quad16 r;
    if (self->anchorObject != 0) {
        ConvertPositionToWorld((BaseObject*)self->anchorObject, (Vec4*)&r);
    } else {
        if (GetActiveSwitchedCollider() != 0) {
            r = *(Quad16*)&((PlacedObject*)GetActiveSwitchedCollider())->worldPos;
            ((Vec4*)&r)->z += g_cameraTargetHeight;
        } else {
            r = *(Quad16*)g_camera->position;
        }
    }
    return r;
}

// Gives the eye point: the target point plus a fixed offset (a different one while the player's
// sub-state is 0x22) turned by the controller's yaw and pitch.
Quad16 GetTargetCameraControllerEyePoint(TargetCameraController* self)
{
    Quad16 r;
    Mat3 m;
    Vec4* offset;
    if (g_player != 0 && g_player->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
        offset = &g_cameraEyeOffsetSubState22;
    } else {
        offset = &g_cameraEyeOffset;
    }
    BuildYawPitchMatrix(*(f32*)&self->value, self->pitch, &m);
    Quad16 target = GetCameraControllerTargetPoint(self);
    Vu0::Q(r) = Vu0::Add(Vu0::Q(target), Vu0::Rotate(m, Vu0::Q(*(Quad16*)offset)));
    return r;
}

// Starts the target camera's two looping sound effects as Sly raises the Binocucom (the player's
// update): the zoom sound, paused at once until the zoom moves, and the second sound.
void StartCameraSounds(TargetCameraController* self)
{
    StartSoundEffect(CAMERA_SOUND_ZOOM, &self->zoomSound, 0, 0, CAMERA_SOUND_FAR_RANGE, CAMERA_SOUND_NEAR_RANGE, 1.0f, 0.0f, 0.0f, 0, 0);
    if (self->zoomSound != 0) {
        PauseIopVoice(self->zoomSound->voice);
    }
    StartSoundEffect(CAMERA_SOUND_SECOND, &self->secondSound, 0, 0, CAMERA_SOUND_FAR_RANGE, CAMERA_SOUND_NEAR_RANGE, 1.0f, 0.0f, 0.0f, 0, 0);
    self->soundPaused = 1;
}

// Pushes a value on the controller's stack of four; ignored when full.
void PushStackValue(TargetCameraController* self, s32 value)
{
    s32 count = self->count;
    if ((u32)count < 4) {
        self->items[count] = value;
        self->count = count + 1;
    }
}

// Pops the top value of the controller's stack; -1 when empty.
s32 PopStackValue(TargetCameraController* self)
{
    s32 count = self->count;
    if (count <= 0) {
        return -1;
    }
    count = count - 1;
    self->count = count;
    return self->items[count];
}

// Gives the top value of the controller's stack without removing it; -1 when empty.
s32 PeekStackValue(TargetCameraController* self)
{
    s32 count = self->count;
    if (count <= 0) {
        return -1;
    }
    return self->items[count - 1];
}

// Set-up of the target camera controller: the owner, the zoom divisor 10, the distance factor 0.5,
// no size override and no kept object, and TARGET_CAMERA_MODE_FREE_LOOK on its stack.
void InitTargetCameraController(TargetCameraController* self, Camera* owner)
{
    SetCameraControllerOwner(self, owner);
    self->count = 0;
    self->zoomDivisor = 10.0f;
    PushStackValue(self, TARGET_CAMERA_MODE_FREE_LOOK);
    self->distanceFactor = 0.5f;
    self->sizeOverride = -1.0f;
    self->keptObjectBits = 0;
}

// Activation (slot 0): takes the camera's current heading as the yaw (the pitch starts at
// g_cameraStartPitch), stops the turn and zoom, sets the zoom range (the current zoom down to it
// over zoomDivisor), anchors the look at the target point and sets the close near distance (the
// old one is kept).
void ActivateTargetCameraController(TargetCameraController* self)
{
    Camera* cam = (Camera*)self->owner;
    VectorToAngles((Vec3*)cam->forward, &self->yaw, &self->pitch);
    f32 divisor = self->zoomDivisor;
    self->pitch = g_cameraStartPitch;
    self->yawSpeedBits = 0;
    self->pitchSpeedBits = 0;
    self->zoomFractionBits = 0;
    self->zoomSpeedBits = 0;
    f32 zoom = cam->zoomGoal;
    self->zoomMax = zoom;
    self->zoomMin = zoom / divisor;
    Quad16 targetPoint = GetCameraControllerTargetPoint(self);
    SetCameraLookAnchor(cam, &targetPoint);
    self->savedNearDistance = cam->nearDistance;
    SetCameraNearDistance(cam, TARGET_CAMERA_NEAR_DISTANCE);
}

// v limited to [lo, hi].
static inline f32 ClampFloat(f32 v, f32 lo, f32 hi)
{
    if (v < lo) {
        return lo;
    }
    if (hi < v) {
        return hi;
    }
    return v;
}

// The fraction of the way v lies from r[0] to r[1], 0 when the two are equal.
static inline f32 RangeFraction(const f32* r, f32 v)
{
    if (r[0] == r[1]) {
        return 0.0f;
    }
    return (v - r[0]) / (r[1] - r[0]);
}

// The point a fraction t of the way from r[0] to r[1].
static inline f32 RangeLerp(const f32* r, f32 t)
{
    return (1.0f - t) * r[0] + t * r[1];
}

// v made unit length.
static inline Vu0::Vec Normalized(Vu0::Vec v)
{
    return Vu0::DivX(v, Vu0::Length(v));
}

// Vu0::Vec::Scalar with its slot written straight through the frame: Scalar's reference keeps the
// slot's address in a register that CSE later reuses for a local at the same place (the &off
// passed to ComputeDirectionFromAngles), where retail forms that address afresh.
static inline Vu0::Vec ScalarHere(f32 f)
{
    Vu0::Slot t;
    *(u128*)&t = Vu0::FromFloat(f);
    Vu0::Vec r;
    r.q = *(u128*)&t;
    return r;
}

// a when t is 0, b when t is 1, linear between.
static inline f32 Blend(f32 t, f32 a, f32 b)
{
    return (1.0f - t) * a + t * b;
}

// Per-frame update of the target camera controller. Its mode (from a value stack) picks how the
// zoom fraction moves (stick, fit to a kept object, fixed, none) and drives the zoom sound; the
// sticks then give yaw and pitch speeds (mode 2 aims within a collider's ranges, 3 looks at an
// object, 4 frames one directly), and it ends in UpdateOrbitCameraPlacement.
void UpdateTargetCameraController(TargetCameraController* self, CameraPlacement* placement, PadRecord* pad, f32 dt)
{
    Quad16 target = GetCameraControllerTargetPoint(self);
    Quad16 eye;
    Camera* cam = self->owner;
    f32 ease = g_cameraPlacementEase;
    s32 mode;
    // What UpdateOrbitCameraPlacement gets: its flag, and the blend from the default spring
    // settings toward the mode's distance and height.
    s32 orbitFlag;
    f32 blend;
    f32 orbitDistance;
    f32 orbitHeight;

    if (dt == 0.0f) {
        return;
    }
    // The zoom, by the mode on top of the value stack.
    mode = PeekStackValue(self);
    switch (mode) {
    // The right stick's y zooms in and out, at a speed by a quadratic of the zoom fraction and the
    // stick's signed square.
    case TARGET_CAMERA_MODE_FREE_LOOK: {
        f32 fraction = self->zoomFraction;
        f32 speed = (g_cameraStickSpeedCurve[0] + fraction * (g_cameraStickSpeedCurve[1] + fraction * g_cameraStickSpeedCurve[2])) * pad->secondStickY * __builtin_fabsf(pad->secondStickY);
        self->zoomSpeed = speed;
        self->zoomFraction = ClampFloat(fraction + speed * dt, 0.0f, 1.0f);
        break;
    }
    // Modes 1 and 2: the zoom that keeps the kept object (as it will be in 0.1 s) in view; ease
    // toward it with a ramp that is faster the further off it is, or let the zoom's speed die away
    // when it is close enough.
    case TARGET_CAMERA_MODE_KEEP_IN_VIEW:
    case TARGET_CAMERA_MODE_AIM: {
        PlacedObject* kept = (PlacedObject*)self->keptObject;
        s32 mustZoomOut = 0; // the object leaves the view at the present zoom
        f32 zoom;
        if (kept != 0) {
            Vec4 pos;
            Vec4 span;
            Vec4 mid;
            Vec4 toMid;
            Vec4 inView;
            f32 size = (0.0f < self->sizeOverride) ? self->sizeOverride : kept->boundRadius;
            f32 dist = Vu0::ToFloat(Vu0::Length(Vu0::Sub(Vu0::Vec::Of(g_camera->position), Vu0::Vec::Of(kept->worldPos))));
            // The view angle the object's size asks for, and the one that holds its whole path
            // (now to 0.1 s on) in the camera's view.
            f32 fov = 2.0f * Arctangent(size / (self->distanceFactor * dist));
            fov = self->zoomMin >? fov;
            ComputeObjectFrameAtTime(kept, 0, 0.1f, &pos, 0, 0, 0);
            Vu0::Q(span) = Vu0::Sub(Vu0::Vec::Of(pos), Vu0::Vec::Of(kept->worldPos)).q;
            Camera* gc = g_camera;
            Vu0::Q(mid) = Vu0::Add(Vu0::Vec::Of(kept->worldPos), Vu0::MulX(Vu0::Vec::Of(span), Vu0::Vec::Scalar(0.5f))).q;
            f32 reach = size + Vu0::ToFloatMoved(Vu0::Length(Vu0::Vec::Of(span))) * 0.5f;
            // The middle in the camera's frame: x across the screen, y up it, z ahead.
            Vu0::Q(toMid) = Vu0::Sub(Vu0::Vec::Of(mid), Vu0::Vec::Of(gc->position)).q;
            Vu0::Q(toMid) = Vu0::RotateTransposed(*(Mat3*)gc->rotation, Vu0::Vec::Of(toMid)).q;
            inView.x = -toMid.y;
            inView.y = toMid.z;
            inView.z = toMid.x;
            f32 fit;
            if (0.0001f < inView.z) {
                f32 across = 2.0f * Arctangent((__builtin_fabsf(inView.x) + reach) / (inView.z * gc->aspectScale));
                f32 up = 2.0f * Arctangent((__builtin_fabsf(inView.y) + reach) / inView.z);
                fit = self->zoomMax <? (up >? across);
            } else {
                fit = self->zoomMax;
            }
            zoom = ClampFloat(1.0f - RangeFraction(&self->zoomMin, fov >? fit), 0.0f, 1.0f);
            if (fov < fit && zoom < self->zoomFraction) {
                mustZoomOut = 1;
            }
        } else {
            zoom = 0.0f;
        }
        if ((D_00270518 != 1 && (mustZoomOut || (zoom < self->zoomFraction && (self->zoomSpeed < 0.0f || 0.025f < self->zoomFraction - zoom))))
            || (self->zoomFraction < zoom && (0.0f < self->zoomSpeed || 0.035f < zoom - self->zoomFraction))) {
            void* profile;
            RampProfile scaled;
            if (!mustZoomOut) {
                // Up to four times faster the further off the zoom is.
                f32 gap = __builtin_fabsf(zoom - self->zoomFraction);
                f32 speedUp[2] = { 1.0f, 4.0f };
                f32 rampScale = (1.0f - gap) * speedUp[0] + gap * speedUp[1];
                scaled = *(RampProfile*)g_cameraZoomRampFar;
                scaled.maxAccel *= rampScale;
                scaled.maxSpeed *= rampScale;
                scaled.endSpeed *= rampScale;
                profile = &scaled;
            } else {
                profile = g_cameraZoomRampNear;
            }
            self->zoomFraction = ApproachValueClampingVelocity(self->zoomFraction, self->zoomSpeed, zoom, dt, profile, &self->zoomSpeed);
        } else {
            self->zoomSpeed = ApproachValueWithRamp(self->zoomSpeed, 0.0f, dt, (RampProfile*)g_cameraZoomSpeedDecayRamp, 0);
            self->zoomFraction = ClampFloat(self->zoomFraction + self->zoomSpeed * dt, 0.0f, 1.0f);
        }
        break;
    }
    // Mode 3: ease toward the fixed zoom fraction D_002704F8.
    case TARGET_CAMERA_MODE_LOOK_AT: {
        f32 fraction = ClampFloat(ApproachValueWithRamp(self->zoomFraction, D_002704F8, dt, (RampProfile*)g_cameraZoomFractionRamp, 0), 0.0f, 1.0f);
        f32 previous = self->zoomFraction;
        self->zoomFraction = fraction;
        self->zoomSpeed = (fraction - previous) / dt;
        break;
    }
    case TARGET_CAMERA_MODE_CLOSE_UP:
        break;
    }

    // The zoom sound plays while the zoom moves, louder and higher the faster.
    PlayingSound* sound = self->zoomSound;
    if (sound != 0) {
        if (self->zoomSpeed != 0.0f) {
            if (self->soundPaused != 0) {
                ResumeIopVoice(sound->voice);
                self->soundPaused = 0;
            }
            SetSoundRecordPitch(self->zoomSound, ClampFloat(__builtin_fabsf(self->zoomSpeed), -1.0f, 1.0f));
            SetSoundRecordVolume(self->zoomSound, ClampFloat(__builtin_fabsf(self->zoomSpeed) * 0.5f + 0.5f, 0.0f, 1.0f));
        } else if (self->soundPaused == 0) {
            PauseIopVoice(sound->voice);
            self->soundPaused = 1;
        }
    }

    // Apply the zoom to the camera, then place the view by the mode.
    f32 zoom = RangeLerp(&self->zoomMin, 1.0f - self->zoomFraction);
    if (AreFloatsNearlyEqual(cam->zoom, zoom, CAMERA_ZOOM_EPSILON) == 0) {
        SnapCameraZoom(cam, zoom);
    }

    switch (mode) {
    // Modes 0 and 1: the sticks turn the view (not while the player is in control outside the
    // Binocucom); the turn speeds ramp down, are capped by the zoom, and the pitch follows the
    // option's inversion.
    case TARGET_CAMERA_MODE_FREE_LOOK:
    case TARGET_CAMERA_MODE_KEEP_IN_VIEW: {
        f32 stickX = ClampToMagnitude(pad->stickX + pad->secondStickX, 1.0f);
        f32 stickY = ClampToMagnitude(pad->stickY, 1.0f);
        if (g_player != 0 && g_player == GetActiveSwitchedCollider() && g_player->subState != PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
            stickY = 0.0f;
            stickX = 0.0f;
        }
        // Zoomed in, the turn is slower (in mode 1) and its speed capped lower.
        f32 viewZoom = g_camera->zoom;
        f32 speedCap = viewZoom * 1.3f;
        f32 scale = (1.0f - viewZoom) * 0.5f + viewZoom;
        if (mode == TARGET_CAMERA_MODE_FREE_LOOK) {
            scale = 1.0f;
        }
        // The sticks' cubes push the turn speeds; pushing against a speed stops it first.
        f32 yawPush = -stickX * stickX * stickX * (scale * 10.0f);
        if (yawPush * self->yawSpeed <= 0.0f) {
            self->yawSpeed = 0.0f;
        }
        f32 pitchPush = stickY * stickY * stickY * (scale * 10.0f);
        if ((mode == TARGET_CAMERA_MODE_FREE_LOOK && (g_saveData->optionFlags & GAME_OPTION_INVERT_LOOK) == 0)
            || (mode == TARGET_CAMERA_MODE_KEEP_IN_VIEW && (g_saveData->optionFlags & GAME_OPTION_INVERT_TURRET) == 0)) {
            pitchPush = -pitchPush;
        }
        f32 zero = 0.0f;
        if (pitchPush * self->pitchSpeed <= zero) {
            self->pitchSpeed = zero;
        }
        self->yawSpeed = ApproachValueWithRamp(self->yawSpeed, zero, dt, (RampProfile*)g_cameraTurnSpeedDecayRamp, 0);
        self->pitchSpeed = ApproachValueWithRamp(self->pitchSpeed, zero, dt, (RampProfile*)g_cameraTurnSpeedDecayRamp, 0);
        self->yawSpeed = ClampToMagnitude(self->yawSpeed + yawPush * dt, speedCap * 0.9f);
        self->pitchSpeed = ClampToMagnitude(self->pitchSpeed + pitchPush * dt, speedCap * 0.8f);
        self->yaw = WrapAngle(self->yaw + self->yawSpeed * dt);
        self->pitch = ClampFloat(self->pitch + self->pitchSpeed * dt, g_cameraPitchMin, g_cameraPitchMax);
        eye = GetTargetCameraControllerEyePoint(self);
        // Over half a second from the switch, from the default springs to the mode's.
        f32 sinceSwitch = (g_gameClock.time - cam->controllerSwitchTime) * 2.0f;
        blend = ClampFloat(sinceSwitch, 0.0f, 1.0f);
        if (g_player != 0 && g_player->subState == PLAYER_SUBSTATE_BINOCUCOM_LOOK) {
            orbitFlag = 0;
            orbitHeight = 0.0f;
            orbitDistance = 0.0f;
        } else {
            orbitHeight = -50.0f;
            orbitDistance = 400.0f;
            orbitFlag = 1;
        }
        break;
    }
    // Mode 2: aim from the active collider, at the kept object or at a point the stick moves on
    // screen, held within the collider's yaw and pitch ranges.
    case TARGET_CAMERA_MODE_AIM: {
        ease = 0.0f;
        Quad16 pt;
        pt = GetCameraControllerTargetPoint(self);
        PlayerLinkedCollider* coll = (PlayerLinkedCollider*)GetActiveSwitchedCollider();
        Mat3 basis;
        Vec4 dir;
        if (coll->lookFromKeptObject != 0) {
            Vu0::Q(dir) = Vu0::Sub(Vu0::Vec::Of(((PlacedObject*)self->keptObject)->worldPos), Vu0::Vec::Of(pt)).q;
        } else {
            Vec4 screen;
            Vec4 moved;
            Vec4 ahead;
            Vec4 world;
            Vec4 push;
            const u128* rows = (const u128*)cam->rotation;
            Vu0::Vec row0, row1, row2;
            row0.q = rows[0];
            row1.q = rows[1];
            row2.q = rows[2];
            Vu0::Q(ahead) = Vu0::Add(Vu0::Vec::Of(pt), Vu0::RotateRowsTied(row0, row1, row2, Vu0::MulX(Vu0::Vec::Of(g_unitXVector), Vu0::Vec::Scalar(100.0f)))).q;
            ProjectPointToCamera(g_camera, &ahead, (f32*)&screen);
            push.x = pad->stickX;
            if (g_saveData->optionFlags & GAME_OPTION_INVERT_TURRET) {
                push.y = pad->stickY;
            } else {
                push.y = -pad->stickY;
            }
            push.z = 0.0f;
            Vu0::Q(moved) = Vu0::MulAddX(Vu0::Vec::Of(screen), Vu0::Vec::Of(push), Vu0::Vec::Scalar(g_cameraAimPushSpeed * dt)).q;
            UnprojectCameraPoint(g_camera, (f32*)&moved, &world);
            Vu0::Q(dir) = Vu0::Sub(Vu0::Vec::Of(world), Vu0::Vec::Of(pt)).q;
        }
        BuildBasisFromX(&dir, &basis);
        f32 yaw;
        f32 pitch;
        VectorToAngles((Vec3*)&basis, &yaw, &pitch);
        orbitFlag = 1;
        orbitDistance = 20.0f;
        orbitHeight = -7.0f;
        blend = 0.0f;
        f32 dy = ClampToRange((ValueRange*)&coll->yawMin, WrapAngle(yaw - coll->baseYaw));
        f32 dp = ClampToRange((ValueRange*)&coll->pitchMin, WrapAngle(pitch - coll->basePitch));
        self->yaw = WrapAngle(coll->baseYaw + dy);
        self->pitch = WrapAngle(coll->basePitch + dp);
        eye = GetTargetCameraControllerEyePoint(self);
        break;
    }
    // Mode 3: look at the object D_002704F4 from the far side of the target.
    case TARGET_CAMERA_MODE_LOOK_AT: {
        PlacedObject* obj = (PlacedObject*)D_002704F4;
        if (obj != 0) {
            Vec4 toObject;
            Vu0::Q(toObject) = Normalized(Vu0::Sub(Vu0::Vec::Of(obj->worldPos), Vu0::Vec::Of(target))).q;
            self->yaw = ArctangentOfRatio(toObject.y, toObject.x);
            Vu0::Q(eye) = Vu0::Add(Vu0::Vec::Of(target), Vu0::MulX(Vu0::Vec::Of(toObject), Vu0::Vec::Scalar(-Vu0::ToFloat(Vu0::Length(Vu0::Vec::Of(g_cameraEyeOffsetSubState22)))))).q;
        } else {
            eye = GetTargetCameraControllerEyePoint(self);
        }
        blend = 0.5f;
        orbitHeight = -7.0f;
        orbitDistance = 20.0f;
        orbitFlag = 1;
        break;
    }
    // Mode 4: a close-up of the speaker of a held item's arc, placed directly from the speaker's
    // close-up settings.
    case TARGET_CAMERA_MODE_CLOSE_UP: {
        HeldItemSparkle* s;
        if (g_leftArcElement.fade == 1) {
            s = &g_leftArcElement;
        } else {
            s = (g_rightArcElement.fade == 1) ? &g_rightArcElement : 0;
        }
        PlacedObject* obj = (PlacedObject*)D_002704F4;
        if (obj == 0 && s != 0) {
            obj = (PlacedObject*)s->special;
        }
        if (s == 0 || s->target == 0 || obj == 0) {
            return;
        }
        Quad16 pos = *(Quad16*)&obj->worldPos;
        // the arc's target, a caption speaker: class 0x66 by its colour at 0x2D0 and walker at
        // 0x334 (pooled_object.cpp's CaptionSpeaker) [inference]
        f32 sy = ((IdLinkedObject*)s->target)->closeUpScreenY * 2.0f - 1.0f;
        f32 sx = ((IdLinkedObject*)s->target)->closeUpScreenX * 2.0f - 1.0f;
        f32 reach = ((IdLinkedObject*)s->target)->closeUpDistance * 0.22222222f;
        Vec4 dir;
        if (self->anchorObject != 0) {
            ConvertPositionToWorld((BaseObject*)self->anchorObject, (Vec4*)&target);
            Vu0::Q(dir) = Normalized(Vu0::Sub(Vu0::Vec::Of(target), Vu0::Vec::Of(pos))).q;
        } else {
            Vu0::Vec fwd = Vu0::Vec::Of(obj->worldRot.r[0]);
            Vu0::Vec k = Vu0::Vec::Scalar(sx);
            Vu0::Q(dir) = Normalized(Vu0::MulAddX(fwd, Vu0::Vec::Of(obj->worldRot.r[1]), k)).q;
        }
        IdLinkedObject* speaker = (IdLinkedObject*)s->target;
        Vu0::Q(target) = Vu0::Add(Vu0::Add(Vu0::Vec::Of(pos), Vu0::MulX(Vu0::Vec::Of(dir), ScalarHere(reach * 2.0f))), Vu0::Vec::Of(speaker->closeUpOffset)).q;
        f32 heading;
        f32 tilt;
        f32 length;
        ConvertOffsetToSpherical((const Vec4*)&target, (const Vec4*)&pos, &heading, &tilt, &length);
        // Face back at the speaker, turned so it sits at its close-up place on screen.
        f32 viewZoom = cam->zoom;
        f32 yawAngle = heading + PI + sx * viewZoom * cam->aspectScale * 0.5f;
        f32 pitchAngle = -tilt - sy * viewZoom * 0.5f;
        Vec4 off;
        ComputeDirectionFromAngles((Vec3*)&off, heading, tilt, length);
        Vu0::Q(cam->position) = Vu0::Add(Vu0::Vec::Of(pos), Vu0::Vec::Of(off)).q;
        Mat3 yawMatrix;
        Mat3 pitchMatrix;
        Mat3 rollMatrix;
        BuildAxisAngleMatrix(&g_unitZVector, yawAngle, &yawMatrix);
        BuildAxisAngleMatrix(&g_unitYVector, -pitchAngle, &pitchMatrix);
        BuildAxisAngleMatrix(&g_unitXVector, ((IdLinkedObject*)s->target)->closeUpRoll, &rollMatrix);
        Mat3 rot;
        Mat3 yawPitch;
        MulRotationThenCopy(&yawPitch, yawMatrix, pitchMatrix);
        MulRotationThenCopyVia((Mat3*)cam->rotation, rot, yawPitch, rollMatrix);
        UpdateCameraMatrices(cam);
        *(Quad16*)cam->lookFocus = pos;
        return;
    }
    }
    // Orbit the target from the eye point; the blend takes the spring settings from the defaults
    // to the mode's.
    UpdateOrbitCameraPlacement(cam, orbitFlag, (const Vec4*)&eye, (const Vec4*)&target, 0, Blend(blend, 20.0f, orbitDistance), Blend(blend, -7.0f, orbitHeight),
                  Blend(blend, 1.0f, 0.25f), 0.0f, ease, dt);
}

// Deactivation (slot 1): stops its two sounds (the second fades out), puts the camera at the eye
// point looking at the target point, gives back the zoom and (unless something else changed it)
// the near distance, and drops the anchor.
void DeactivateTargetCameraController(TargetCameraController* self)
{
    Quad16 target = GetCameraControllerTargetPoint(self);
    Quad16 eye = GetTargetCameraControllerEyePoint(self);
    Camera* cam = self->owner;
    StopSoundRecord(self->zoomSound, 0);
    StopSoundRecord(self->secondSound, CAMERA_SOUND_SECOND_FADE);
    PlaceCameraLookingAt(cam, (const Vec4*)&eye, (const Vec4*)&target);
    if (AreFloatsNearlyEqual(cam->zoom, self->zoomMax, CAMERA_ZOOM_EPSILON) == 0) {
        SnapCameraZoom(cam, self->zoomMax);
    }
    self->anchorObject = 0;
    if (cam->nearDistance == TARGET_CAMERA_NEAR_DISTANCE) {
        SetCameraNearDistance(cam, self->savedNearDistance);
    }
}

// Sets the owner and puts the identity matrix in the frame block.
void InitFrameCameraController(FrameCameraController* self, Camera* owner)
{
    SetCameraControllerOwner(self, owner);
    CameraFrameBlock* dst = &self->frame;
    *dst = *(CameraFrameBlock*)&g_identityMatrix;
}

// Activation of the frame controller: anchors the camera's look at the previous position of the
// collider on top of the camera's stack.
void ActivateFrameCameraController(FrameCameraController* self)
{
    Camera* cam = self->owner;
    SetCameraLookAnchor(cam, (Quad16*)&((Collider*)cam->stack[0].target)->previousPos);
}

// Places the camera relative to the placed object at the top of its stack: the eye sits 10 units
// along the object's frame rotated by the controller's frame, the target is offset by a rotated
// vector, and UpdateOrbitCameraPlacement gets distance, height and zoom values blended over one
// second from the defaults (20, -7, 1) to (100, -15, 0.25).
void UpdateFrameCameraController(FrameCameraController* self, f32 dt)
{
    Camera* cam = self->owner;
    PlacedObject* frame = (PlacedObject*)cam->stack[0].target;
    Mat3 basis;
    Vec4 offset;
    Vec4 eye;
    Vec4 target;
    MulRotationCopied(&basis, frame->worldRot, *(Mat3*)&self->frame);
    Vu0::Q(eye) = Vu0::MulAddX(Vu0::Vec::Of(frame->worldPos), Vu0::Vec::Of(basis.r[0]), Vu0::Vec::Scalar(10.0f)).q;
    Vu0::Q(offset) = Vu0::Rotate(frame->worldRot, Vu0::Q(self->targetOffset));
    Vu0::Q(target) = Vu0::Add(Vu0::Q(frame->worldPos), Vu0::Q(offset));
    Vu0::Q(eye) = Vu0::Add(Vu0::Q(eye), Vu0::Q(offset));
    f32 blend = ClampFloat(g_gameClock.time - cam->controllerSwitchTime, 0.0f, 1.0f);
    // Written blend-first: Blend's operand order changes the code.
    f32 rest = 1.0f - blend;
    UpdateOrbitCameraPlacement(cam, 1, &target, &eye, 0, blend * 100.0f + rest * 20.0f, blend * -15.0f + rest * -7.0f, blend * 0.25f + rest, 0.0f, 0.0f, dt);
}

// Slot 0 of the value controller (activate): keeps the object that pushed it.
void ActivateValueCameraController(ValueCameraController* self, void* target) { self->ptr = target; }

// Slot 1 of the value controller (deactivate): clears its value word.
void DeactivateValueCameraController(ValueCameraController* self) { self->value = 0; }

// Sets the camera's position and orientation from the lookup object (class 0x4E) that pushed the
// controller: the position comes from a point in the object's frame, and the basis looks at the
// object's target (an object, or a converted position) or, with neither, is built from two stored
// vectors and rotated by the object's matrix. Ends with SetCameraPlacement.
void UpdateValueCameraController(ValueCameraController* self)
{
    Vec4 pos;
    Mat3 basis;
    Vec4 lookVector;
    Vec4 lookDirection;
    Mat3 rotatedCopy;
    Mat3 rotatedSecondCopy;
    LookupObject* lookup = (LookupObject*)self->ptr;
    Camera* cam = self->owner;
    // The position from the object's anchor; the basis looks at the object's target, else is the
    // object's stored forward and up turned by its matrix.
    TransformPointBetweenFrames(lookup, 0, &lookup->anchor, &pos);
    if (lookup->lookObject != 0) {
        Vu0::Q(lookVector) = Vu0::Sub(Vu0::Q(lookup->lookObject->worldPos), Vu0::Q(pos));
        BuildBasisFromX(&lookVector, &basis);
    } else if (lookup->lookPoint != 0) {
        ConvertPositionToWorld(lookup->lookPoint, &lookVector);
        Vu0::Q(lookDirection) = Vu0::Sub(Vu0::Q(lookVector), Vu0::Q(pos));
        BuildBasisFromX(&lookDirection, &basis);
    } else {
        BuildBasisFromXAndZHint(&lookup->forwardHint, &lookup->upHint, &basis);
        const Mat3& m = lookup->worldRot;
        u128 row0 = Vu0::RotateUntied(m, Vu0::Q(basis.r[0]));
        u128 row1 = Vu0::RotateUntied(m, Vu0::Q(basis.r[1]));
        u128 row2 = Vu0::RotateUntied(m, Vu0::Q(basis.r[2]));
        Vu0::Q(rotatedSecondCopy.r[0]) = row0;
        Vu0::Q(rotatedCopy.r[0]) = row0;
        Vu0::Q(rotatedSecondCopy.r[1]) = row1;
        Vu0::Q(rotatedCopy.r[1]) = row1;
        Vu0::Q(rotatedSecondCopy.r[2]) = row2;
        Vu0::Q(rotatedCopy.r[2]) = row2;
        Vu0::Q(basis.r[0]) = row0;
        Vu0::Q(basis.r[1]) = row1;
        Vu0::Q(basis.r[2]) = row2;
    }
    SetCameraPlacement(cam, (Quad16*)&lookup->worldPos, (Quad16*)&basis);
}
