// SPDX-License-Identifier: CC0-1.0
// The file from 0x1E2420 to 0x1E5378 (its .rodata from 0x24E5F0, its .data from 0x275970): the
// on-off object and its camera controller, the mesh tables and face tree test, and the world load
// request with its static initialiser (ConstructWorldLoadRequestGlobalAtStartup, retail's constructor list). Its .data
// provably starts at 0x275970: the word before it, g_movieDecodeThread, ends at
// 0x275968, where g_onOffCameraMoveCooldown (a float, aligned to 4) would follow in one file; retail has 8 bytes
// of zeros and puts it on 16, the linker's padding before a new file's .data. Its start in the
// code is a choice, any function start from 0x1E1DB8 to 0x1E2420 (text_format.cpp says why); the
// cut is at 0x1E2420, the first on-off object function. It holds several families; its name is
// ours, after the largest, the on-off object and its camera controller.
#include "common.h"
#include "assist_controller.h"
#include "game_clock.h"
#include "screen_fade.h"
#include "player_state.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "on_off_object.h"
#include "collider.h"
#include "world.h"
#include "camera_controller.h"
#include "camera.h"
#include "globals.h"
#include "buffered_stream.h"
#include "key_id.h"
#include "load_progress.h"
#include "output_buffer.h"
#include "game_progress.h"
#include "flag_table.h"
#include "semaphore_params.h"
#include "thread_params.h"
#include "memory_card.h"
#include "screen_element.h"
#include "vu0.h"
#include "fpu.h"
#include "pad_record.h"
#include "ramp_profile.h"
#include "value_range.h"
#include "render_frame.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/flagged_object.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/memory_card.h"
#include "functions/on_off_object.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/pooled_object.h"
#include "functions/pose_source.h"
#include "functions/selection_menus.h"
#include "functions/sound_system.h"
#include "functions/switched_collider.h"
#include "functions/warp_menu.h"
#include "functions/world_contacts.h"
#include "functions/path_curve.h"
#include "functions/world.h"
#include "functions/buffered_stream.h"

// A full turn, half a turn and a quarter turn in radians.
#define ON_OFF_TWO_PI 6.2831855f
#define ON_OFF_PI 3.1415927f
#define ON_OFF_HALF_PI 1.5707964f

// The on/off object's states (OnOffObject::onOffState).
enum OnOffState {
    ON_OFF_STATE_OFF = 0,
    ON_OFF_STATE_ON = 1
};

// The script events SetOnOffObjectState triggers.
enum OnOffEvent {
    ON_OFF_EVENT_SWITCHED_ON = 2,
    ON_OFF_EVENT_SWITCHED_OFF = 3
};

// The ways the camera controller may place the camera (OnOffObject::orbitFlags bits, and the
// values of OnOffCameraController::mode): one of the rail's two sides, or turning freely round
// the look point.
enum OnOffCameraMode {
    ON_OFF_CAMERA_MODE_START = 0,
    ON_OFF_CAMERA_MODE_SIDE_1 = 1,
    ON_OFF_CAMERA_MODE_SIDE_2 = 2,
    ON_OFF_CAMERA_MODE_SIDES = 3,
    ON_OFF_CAMERA_MODE_FREE = 4
};

// The forced state's value when the state follows the switched collider.
#define ON_OFF_NOT_FORCED (-1)

// The seconds after the stick last turned the camera before the limit drift ramps in; a fresh
// start or a snap sets the last turn this long ago.
#define ON_OFF_CAMERA_TURN_DELAY 10.0f

// The seconds after the controller starts, a snap or the target's pose stamp before the limit
// drift ramps in.
#define ON_OFF_CAMERA_HOLD_DELAY 0.75f

// The world's class (config/us/classes.tsv), created afresh for each level loaded.
#define CLASS_WORLD 0x6C

// The screen owner (SetScreenOwner) while a world loads.
#define WORLD_LOAD_SCREEN_OWNER 2

// A point as TransformPointBetweenFrames writes it and IsPointInsideFaceTree tests it.
struct FacePoint {
    s32 v[4];
};

// A push-out candidate as ComputeConstrainedPushOut hands it to GetSpanCandidateValue.
struct SpanCandidate { u8 pad[0x20]; f32 value; };

typedef f32 (*MeshHitWeigh)(void* ctx, void* a, void* b, MeshHitSample* hit);

// A point of a mesh's tables: a float and a vector (32 bytes).
struct MeshPoint {
    f32 f;
    u8 pad04[0xC];
    Vec4 v;
};

// A link of a mesh's tables: the point it starts at and two other links, or none.
struct MeshLink {
    MeshPoint* point;
    MeshLink* next[2];
};

// The eight scrambled words that locate a level's data on the disc: the key of the sector
// range is w[0] ^ w[5] and w[1] ^ w[7]; two blocks are the same level when w[2] ^ w[6] agree.
struct WorldKeyBlock { u32 w[8]; };

// The world load QueueWorldLoad asks for and RunPendingWorldLoad
// (RunPendingWorldLoad) carries out. Built at startup: its constructor is ConstructWorldLoadRequest; the
// compiler's initialiser and constructor for this file are ConstructWorldLoadRequestGlobal and ConstructWorldLoadRequestGlobalAtStartup
// (config/us/generated.tsv).
struct WorldLoadRequest {
    s32 state;              // 0x00: 1 while a load is queued
    WorldKeyBlock* key;     // 0x04: the level to load, or 0 to stay
    s32 arrivalKeyA;        // 0x08: the ids FindOrActivateSwitchedCollider starts from
    s32 arrivalKeyB;        // 0x0C
    s32 flags;              // 0x10: WorldLoadFlag bits, handed to EnterLevel (g_worldLoadFlags)
    WorldKeyBlock current;  // 0x14: the level loaded last (g_loadedLevelKey)
    WorldLoadRequest();
};

struct SameWorldKey {
    static s32 Of(WorldKeyBlock* a, WorldKeyBlock* b)
    {
        if (a == b) return 1;
        if (b == 0) return 0;
        return ((a->w[2] ^ a->w[6]) ^ (b->w[2] ^ b->w[6])) == 0;
    }
};
struct OwnedStream : BufferedStream {
    void SetOwner(void* o) { owner = o; }
};

extern FlagTable g_flagTable;   // flagged_object.cpp defines it as two byte arrays: retail's two labels
extern u8 D_002623D8[];
extern f32 g_frameStep;
extern s32 D_0026FA64;
extern f32 g_cameraAimSpringStiffness;
extern f32 g_cameraAimSpringDamping;

extern "C" void* FillMemory(void* p, s32 value, s32 size);
extern "C" f32 FloatRemainder(f32 x, f32 y);
extern "C" f32 ArctangentOfRatio(f32 y, f32 x);
LoadProgress* InitLoadProgress(LoadProgress* self, U32P* a, U32P* b, U32P* c, U32P* d);
void BeginLoadProgress(LoadProgress* p);
void EndLoadProgress(LoadProgress* p);
void ComputeConstrainedPushOut(void* ctx, s32 count, Collider** objs, MeshHitWeigh fn, f32 r, f32 limit, void* a4, Vec4* origin, Vec4* out);

f32 g_onOffCameraMoveCooldown = 0.5f;
f32 g_onOffCameraRetryDelay = 2.0f;
s32 g_onOffCameraPushDisabled = 0;
f32 g_onOffObjectBlockDefaults[16] = { -450.0f, 0, 0, 0, 0, 1.0f, 0, 0, 0, 1.0f, 0, 0, 125.0f, 1.0f, 0, 0 };
f32 g_onOffCameraOrbitLimits[20] = { -3.4028235e38f, 3.4028235e38f, -3.4028235e38f, 3.4028235e38f, -3.4028235e38f, 3.4028235e38f, 0, -0.1f,
                        1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 1.0f, 0, 1.0f, 1.0f, 0, 0 };
f32 g_onOffObjectQuad450Default[4] = { 0, 0.5f, 0, 0 };
f32 g_onOffObjectPackDefault[2] = { 0, 3.4028235e38f };
f32 g_onOffCameraTurnLimit = 2.5f;
f32 g_onOffCameraAimGain = 2.5f;
f32 g_onOffCameraStepRate[4] = { 15.0f, 0.0f, 0.0f, 0.0f };
f32 g_onOffCameraTurnTiltCoefficients[4] = { 1.0f, -2.0f, -2.0f, 0.0f };
f32 g_onOffCameraTurnTiltLimits[2] = { 1.0f, 2.0f };
f32 g_onOffCameraAngleProfileScales[6] = { 0.5f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f };
f32 g_onOffCameraTurnBlendCoefficients[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
RampProfile g_onOffCameraFadeRamp = { 4.0f, 0.0f, 0.25f, 0.0f };
RampProfile g_onOffCameraAngleRamp = { 2.5f, 0.0f, 0.35f, 15.0f };
Vec4 g_onOffCameraProbeOffsets[5] = { { 0, 0, 0, 0 }, { 0, -50.0f, 0, 0 }, { 0, 50.0f, 0, 0 }, { 0, 0, 75.0f, 0 }, { 0, 0, -50.0f, 0 } };

// Gives the block at 0x2F0 of the object, or the default block when there is no object.
void* GetOnOffObjectBlock(OnOffObject* self) { return self ? (void*)&self->cameraBlock : (void*)g_onOffObjectBlockDefaults; }

// The orbit's polynomial block: three rows of four floats, cleared before the blend fills them.
struct OrbitPoly {
    f32 f[12];
    void Clear() { FillMemory(this, 0, (s32)sizeof(*this)); }
};

// Gives the point the camera looks at: the placement's pose position and tracked position blended
// by the block's trackedBlend and, when an on/off object is given, moved along the rail's frame by
// the block's look scales times the point's own rail coordinates.
void BlendOnOffCameraPoint(void* block, CameraPlacement* placement, Vec4* out, OnOffObject* object)
{
    OnOffCameraBlock* cameraBlock = (OnOffCameraBlock*)block;
    f32 trackedBlend = cameraBlock->trackedBlend;
    Vu0::Q(*out) = Vu0::MulXSum(Vu0::Q(placement->pose.position), Vu0::Scalar(1.0f - trackedBlend), Vu0::Q(placement->trackedPosition), Vu0::Scalar(trackedBlend));
    if (object != 0) {
        Vec4 railPos;
        OrbitPoly poly;
        Vec4 dir;
        // Only the linear term of each coordinate's polynomial: scale x, y and z.
        poly.Clear();
        poly.f[1] = cameraBlock->lookScaleX;
        poly.f[5] = cameraBlock->lookScaleY;
        poly.f[9] = cameraBlock->lookScaleZ;
        // The rail coordinates are wanted as they are, not as an angle.
        s32 savedCylindrical = object->usesCylindricalFrame;
        object->usesCylindricalFrame = 0;
        PlaceOnOffCameraFrame(object, out, &railPos, &dir);
        PlaceOnOffCameraOrbit(object->orbitAngle, 0.0f, object, (f32*)&railPos, poly.f, g_onOffCameraOrbitLimits, ON_OFF_CAMERA_MODE_SIDE_1, out);
        object->usesCylindricalFrame = savedCylindrical;
    }
}

// The class's init method (slot 0): sets an on/off object's defaults: copies the default camera
// block, 2-second ramp times and speeds of 1 for the limit and hold drifts, the two-bit field at
// flags bit 40 to 1, the turn axis and forced state to none and the look-at lead's curve and range.
void InitOnOffObject(OnOffObject* self)
{
    InitPlacedObject(self);
    self->cameraBlock = *(OnOffCameraBlock*)g_onOffObjectBlockDefaults;
    self->limitRampTime = 2.0f;
    self->limitSpeed = 1.0f;
    self->flags = (self->flags & ~(3ULL << 40)) | (1ULL << 40);
    self->holdRampTime = 2.0f;
    self->holdSpeed = 1.0f;
    self->axisMode = -1;
    self->lookOffsetCurve = *(OnOffQuad*)g_onOffObjectQuad450Default;
    self->lookOffsetRange = *(OnOffPackedPair*)g_onOffObjectPackDefault;
    self->forcedState = ON_OFF_NOT_FORCED;
}

// The class's unregister method: unregisters the placed object, switches it off and drops its
// queued calls.
void UnregisterOnOffObject(OnOffObject* self)
{
    UnregisterPlacedObject(self);
    SetOnOffObjectState(self, ON_OFF_STATE_OFF);
    RemoveQueuedCalls(self->world, 2, 0, self, -1, 0);
}

// Reads an on/off object: rotation, position, its mesh tables, then either a rail curve (created
// from an index, with its total length kept) or an own frame (rotation and position), and its
// property records.
void LoadOnOffObject(OnOffObject* self, void* stream)
{
    ReadBufferedRotation3((BufferedStream*)stream, &self->rot);
    ReadBufferedVector3((BufferedStream*)stream, &self->pos);
    const BaseObjectDescriptor* desc = self->desc;
    if (desc->recomputeFrame != 0) {
        desc->recomputeFrame(self);
    }
    ReadMeshTables(stream, &self->meshPointCount, &self->meshPoints, &self->meshLinkCount, &self->faceTree);
    s32 curveIndex = ReadBufferedS8((BufferedStream*)stream);
    if (curveIndex != -1) {
        PathCurve* curve = CreatePathCurve(curveIndex);
        self->curve = curve;
        void (*read)(PathCurve*, BufferedStream*) = curve->vt->read;
        if (read != 0) {
            read(curve, (BufferedStream*)stream);
        }
        PathCurve* loaded = self->curve;
        self->lastCurveValue = loaded->lengths[loaded->count - 1];
    } else {
        ReadBufferedRotation3((BufferedStream*)stream, &self->fixedFrame);
        ReadBufferedVector3((BufferedStream*)stream, &self->frameOrigin);
        self->lastCurveValue = 0.0f;
    }
    // A curve rail has both sides; the object's own frame only side 1 (both allow free turning).
    self->orbitFlags = (self->curve != 0) ? (ON_OFF_CAMERA_MODE_SIDES | ON_OFF_CAMERA_MODE_FREE)
                                          : (ON_OFF_CAMERA_MODE_SIDE_1 | ON_OFF_CAMERA_MODE_FREE);
    ReadPropertyRecords(self, stream);
}

// The object's start method: the placed object's.
void StartOnOffObject(OnOffObject* self)
{
    StartPlacedObject(self);
}

// Changes the state. On pushes a camera controller and triggers the switched-on script event;
// off removes the camera controllers this object pushed and triggers the switched-off event.
// Stamps the change time.
void SetOnOffObjectState(void* selfv, s32 state)
{
    OnOffObject* self = (OnOffObject*)selfv;
    if (self->onOffState == state) return;
    // Written with the goto: an if/else-if chain or a nested if storing the state once (or in
    // each branch) lays the branches out differently from retail.
    if (state != ON_OFF_STATE_OFF) {
        if (state != ON_OFF_STATE_ON) {
            self->onOffState = state;
            goto stamp;
        }
        Camera* camera = g_camera;
        PushCameraController(camera, self->controllerKindBase + 2, &camera->onOffController, self->switchedCollider, self);
        TriggerScriptEvent(self, ON_OFF_EVENT_SWITCHED_ON, 0, 0);
    } else {
        Camera* camera = g_camera;
        RemoveCameraControllers(camera, CAMERA_MATCH_ARGUMENT, -1, 0, 0, self);
        TriggerScriptEvent(self, ON_OFF_EVENT_SWITCHED_OFF, 0, 0);
    }
    self->onOffState = state;
stamp:
    self->stateChangeTime = g_gameTime;
}

// Sets the forced state (ON_OFF_NOT_FORCED for none) and, if it changed, updates the state at once.
void SetOnOffObjectForcedState(void* selfv, s32 value)
{
    OnOffObject* self = (OnOffObject*)selfv;
    if (value == self->forcedState) return;
    self->forcedState = value;
    UpdateOnOffObjectState(self, 0, 0);
}

// Decides the on/off state from the active switched collider: forced state if set, else on while
// the collider's position is inside the object's face tree. A change of collider switches off
// first. While the player is in the air with the camera not snapping, and no forced state, it
// leaves the state as it is (unless the object updates in the air).
void UpdateOnOffObjectState(OnOffObject* self, s32 ignoredA, s32 ignoredB)
{
    FacePoint localPos;
    void* collider = GetActiveSwitchedCollider();
    if (collider == 0) {
        return;
    }
    if (collider != self->switchedCollider) {
        SetOnOffObjectState(self, ON_OFF_STATE_OFF);
        self->switchedCollider = collider;
    }
    s32 state;
    if (self->forcedState == ON_OFF_NOT_FORCED) {
        TransformPointBetweenFrames(0, self, &((PlacedObject*)collider)->worldPos, (Vec4*)&localPos);
        state = IsPointInsideFaceTree((FaceTreeNode*)self->faceTree, &localPos) != 0;
    } else {
        state = self->forcedState;
    }
    if (self->updatesInAir == 0 && collider == (u8*)g_player && ((Player*)collider)->state == PLAYER_STATE_AIR &&
        g_camera->snapping == 0 && self->forcedState == ON_OFF_NOT_FORCED) {
        return;
    }
    SetOnOffObjectState(self, state);
}

// Updates the placed object and, unless it is forced off, queues a state update.
void UpdateOnOffObject(OnOffObject* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    if (self->forcedState != ON_OFF_STATE_OFF) {
        AppendQueuedCall(self->world, (void*)(void (*)(OnOffObject*, s32, s32))UpdateOnOffObjectState, self, 0, 0);
    }
}

// The object's draw method: the placed object's.
void DrawOnOffObject(OnOffObject* self, void* camera, void* matrix)
{
    DrawPlacedObject(self, camera, matrix);
}

// Freezes or thaws the placed object; freezing also switches it off.
void SetOnOffObjectFrozen(OnOffObject* self, s32 frozen)
{
    SetPlacedObjectFrozen(self, frozen);
    if (frozen != 0) {
        SetOnOffObjectState(self, ON_OFF_STATE_OFF);
    }
}

// Sets the block's look-point scales: x and y to value, z to 1.
void SetOnOffObjectBlockValue(OnOffObject* self, f32 value) { self->cameraBlock.lookScaleY = value; self->cameraBlock.lookScaleZ = 1.0f; self->cameraBlock.lookScaleX = value; }

// Gives the eye point in the rail's local frame at the object's current rail angle (for a curve,
// a circle, or the object's own frame), and the rail's tangent direction in *dir.
void PlaceOnOffCameraFrame(OnOffObject* self, Vec4* eye, Vec4* out, Vec4* dir)
{
    Vec4 localEye;
    Vec4 railPoint;
    Mat3 railFrame;
    TransformPointBetweenFrames(0, self, eye, &localEye);
    if (self->curve != 0) {
        // A curve: its point and tangent at the angle (a length along it).
        void (*sample)(PathCurve*, f32, Vec4*, Vec4*) = self->curve->vt->sampleAtLength;
        if (sample != 0) {
            sample(self->curve, self->orbitAngle, &railPoint, dir);
        }
        BuildBasisFromXAndZHint(dir, &g_unitZVector, &railFrame);
        Vu0::Q(*out) = Vu0::RotateTransposed(railFrame, Vu0::Sub(Vu0::Q(localEye), Vu0::Q(railPoint)));
    } else if (self->orbitsPoint != 0) {
        // A circle round orbitCentre: the angle is an arc length, the tangent is across the radius.
        Vec4 radial;
        ComputePolarOffset((Vec3*)&radial, self->orbitAngle / self->orbitRadius, self->orbitRadius, 0.0f);
        Vu0::Q(railPoint) = Vu0::Add(Vu0::Q(self->orbitCentre), Vu0::Q(radial));
        u128 tangent = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(radial));
        Vu0::Q(*dir) = Vu0::DivX(tangent, Vu0::Length(tangent));
        BuildBasisFromXAndZHint(dir, &g_unitZVector, &railFrame);
        Vu0::Q(*out) = Vu0::RotateTransposed(railFrame, Vu0::Sub(Vu0::Q(localEye), Vu0::Q(railPoint)));
    } else {
        // The object's own fixed frame.
        *dir = g_unitXVector;
        Vu0::Q(*out) = Vu0::RotateTransposed(self->fixedFrame, Vu0::Sub(Vu0::Q(localEye), Vu0::Q(self->frameOrigin)));
    }
}

// The angle along the rail of a side's camera: side 1 is ahead of the angle by offset, side 2
// behind it.
static inline f32 SideRailAngle(f32 angle, f32 offset, s32 mode)
{
    f32 sideAngle;
    if (mode != ON_OFF_CAMERA_MODE_SIDE_1) {
        sideAngle = angle - offset;
    } else {
        sideAngle = angle + offset;
    }
    return sideAngle;
}

// Gives in *out the camera point on an on/off object's rail: three coordinates from quadratic
// polynomials of the rail coordinates x clamped to ranges, positioned on the rail (a curve, a
// circle of orbitRadius, or the object's own frame) at the angle plus or minus offset (mode is
// the side), in the object's world frame.
void PlaceOnOffCameraOrbit(f32 angle, f32 offset, OnOffObject* self, f32* x, f32* poly, f32* range, s32 mode, Vec4* out)
{
    Vec4 railOffset;
    Vec4 dir;
    Vec4 railPoint;
    Mat3 railFrame;
    Vec4 rotated;
    // The offset from the rail: each coordinate a quadratic of x clamped to its range; side 2
    // mirrors it to the other side. A counted-down do-while over walking pointers: an indexed
    // for loop over the three coordinates compiles differently.
    s32 remaining = 2;
    f32* coordinate = &railOffset.x;
    do {
        f32 value = poly[0] + x[0] * (poly[1] + x[0] * poly[2]);
        f32 lo = range[0];
        f32 hi = range[1];
        if (value < lo) {
            value = lo;
        } else if (hi < value) {
            value = hi;
        }
        *coordinate++ = value;
        x++;
        range += 2;
        poly += 4;
    } while (--remaining >= 0);
    if (mode == ON_OFF_CAMERA_MODE_SIDE_2) {
        railOffset.x = -railOffset.x;
    }
    if (self->usesCylindricalFrame != 0) {
        ComputePolarOffset((Vec3*)&railOffset, railOffset.x, railOffset.y, railOffset.z);
    }
    // Placed on the rail at the angle moved by offset: in a curve's frame, round a circle, or in
    // the object's own frame.
    if (self->curve != 0) {
        f32 sideAngle = SideRailAngle(angle, offset, mode);
        void (*sample)(PathCurve*, f32, Vec4*, Vec4*) = self->curve->vt->sampleAtLength;
        if (sample != 0) {
            sample(self->curve, sideAngle, &railPoint, &dir);
        }
        BuildBasisFromXAndZHint(&dir, &g_unitZVector, &railFrame);
        Vu0::Q(rotated) = Vu0::Rotate(railFrame, Vu0::Q(railOffset));
    } else if (self->orbitsPoint != 0) {
        f32 circumference = self->orbitRadius * ON_OFF_TWO_PI;
        f32 sideAngle = SideRailAngle(angle, offset, mode);
        f32 wrapped = FloatRemainder(sideAngle, circumference);
        ComputePolarOffset((Vec3*)&railPoint, wrapped / self->orbitRadius, self->orbitRadius, 0.0f);
        u128 tangent = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(railPoint));
        Vu0::Q(railPoint) = Vu0::Add(Vu0::Q(railPoint), Vu0::Q(self->orbitCentre));
        Vu0::Q(dir) = Vu0::DivX(tangent, Vu0::Length(tangent));
        BuildBasisFromXAndZHint(&dir, &g_unitZVector, &railFrame);
        Vu0::Q(rotated) = Vu0::Rotate(railFrame, Vu0::Q(railOffset));
    } else {
        railOffset.x += offset;
        railPoint = self->frameOrigin;
        Vu0::Q(rotated) = Vu0::Rotate(self->fixedFrame, Vu0::Q(railOffset));
    }
    Vu0::Q(railPoint) = Vu0::Add(Vu0::Q(railPoint), Vu0::Q(rotated));
    TransformPointBetweenFrames(self, 0, &railPoint, out);
}

// Starts the controller on an object: reads the target's placement, computes the blended point
// and, for a curved or circular rail, its angle, then stores the camera's angle, distance and
// height relative to it, snaps the camera when the object asks and applies the object's zoom
// override.
void ActivateOnOffCameraController(OnOffCameraController* self, OnOffObject* object)
{
    CameraPlacement placement;
    Vec4 blended;
    Vec4 localPoint;
    Vec4 lookPoint;
    Vec4 offset;
    Camera* cam = self->owner;
    self->active = 1;
    self->ptr = object;
    void* target = cam->stack[0].target;
    void* block = GetOnOffObjectBlock(object);
    GetCameraTargetPlacement(cam, target, &placement, 0.0f);
    BlendOnOffCameraPoint(block, &placement, &blended, 0);
    // Find the rail angle for the target's point, then blend the point again for that angle.
    if (object != 0) {
        if (object->curve != 0) {
            TransformPointBetweenFrames(0, object, &blended, &localPoint);
            void (*findNearest)(PathCurve*, Vec4*, VectorConstraint*, Vec4*, Vec4*, f32*, f32*) = object->curve->vt->findNearestPoint;
            if (findNearest != 0) {
                findNearest(object->curve, &localPoint, 0, 0, 0, 0, &object->orbitAngle);
            }
        } else if (object->orbitsPoint != 0) {
            ComputeOnOffCameraHeading(self, &placement);
        }
        BlendOnOffCameraPoint(block, &placement, &blended, object);
    }
    // Keep the camera where it is: its angle, distance and height around the look point, pulled in
    // by the near distance.
    Vu0::Q(lookPoint) = Vu0::Add(Vu0::Q(blended), Vu0::Q(g_camera->lookOffset));
    ConvertOffsetToCylindrical((const Vec4*)cam->position, &lookPoint, &self->angle, &self->distance, &self->height);
    f32 reach = Fpu::Sqrt(self->distance * self->distance + self->height * self->height);
    f32 scale = (reach - cam->nearDistance) / reach;
    f32 distance = self->distance * scale;
    f32 height = self->height * scale;
    self->height = height;
    self->distance = distance;
    ComputePolarOffset((Vec3*)&offset, self->angle, distance, height);
    Vu0::Q(self->placedPosition) = Vu0::Add(Vu0::Q(lookPoint), Vu0::Q(offset));
    // Reset the timers (as if the stick last turned the camera long ago) and take the object's
    // zoom over.
    self->mode = ON_OFF_CAMERA_MODE_START;
    if (object != 0 && object->snapsCamera != 0) {
        RequestCameraSnap(cam, 0);
    }
    self->lastMoveTime = g_gameClock.time;
    self->holdStartTime = g_gameClock.time;
    self->lastTurnTime = g_gameClock.time - ON_OFF_CAMERA_TURN_DELAY;
    self->userTurned = 0;
    if (object != 0) {
        f32 zoom = object->zoomOverride;
        if (zoom != 0.0f) {
            object->savedZoom = g_camera->zoomGoal;
            g_camera->zoomGoal = zoom;
        }
    }
    SetCameraAimOffsetFromScreenPoint(cam, &lookPoint, ((OnOffCameraBlock*)block)->screenOffsetX, ((OnOffCameraBlock*)block)->screenOffsetY);
}

// Restores the camera's zoom goal from the object it overrode (if it did) and forgets the object.
void DeactivateOnOffCameraController(OnOffCameraController* self)
{
    OnOffObject* object = (OnOffObject*)self->ptr;
    if (object != 0) {
        if (object->zoomOverride != 0.0f) {
            Camera* camera = g_camera;
            camera->zoomGoal = object->savedZoom;
        }
    }
    self->ptr = 0;
}

// Does nothing.
void NoteOnOffCameraControllerPushed(OnOffCameraController* self, s32 ignored)
{
}

// Does nothing.
void NoteOnOffCameraControllerRemoved(OnOffCameraController* self, s32 ignored) {}

// Updates the object's rail angle for the target's point: for a curve it asks the curve for the
// nearest length to the point near the current one [inference], for a circle it takes the angle of
// the point around the centre as an arc length (times the radius).
void ComputeOnOffCameraHeading(OnOffCameraController* self, CameraPlacement* placement)
{
    Vec4 blended;
    Vec4 localPoint;
    Vec4 delta;
    OnOffObject* object = (OnOffObject*)self->ptr;
    if (!object)
        return;
    if (!object->curve && !object->orbitsPoint)
        return;
    BlendOnOffCameraPoint(GetOnOffObjectBlock(object), placement, &blended, 0);
    TransformPointBetweenFrames(0, object, &blended, &localPoint);
    if (object->curve) {
        void (*findNearest)(PathCurve*, f32, Vec4*, VectorConstraint*, Vec4*, Vec4*, f32*, f32*) = object->curve->vt->findNearestNearLength;
        if (!findNearest)
            return;
        findNearest(object->curve, object->orbitAngle, &localPoint, 0, 0, 0, 0, &object->orbitAngle);
    } else {
        Vu0::Q(delta) = Vu0::Sub(Vu0::Q(localPoint), Vu0::Q(object->orbitCentre));
        f32 angle = ArctangentOfRatio(delta.y, delta.x);
        if (angle < 0.0f)
            angle += ON_OFF_TWO_PI;
        object->orbitAngle = angle * object->orbitRadius;
    }
}

// Whether the camera angle has just reached a side's angle: it crossed the side's angle since
// the last update (or sits on it) and is within a quarter turn of it. A macro: the same test as
// an inline function compiles to different code.
#define ON_OFF_HAS_REACHED_SIDE(lastAngle, lastSideAngle, angle, sideAngle)              \
    ((WrapAngle((lastAngle) - (lastSideAngle)) * WrapAngle((angle) - (sideAngle)) <= 0.0f || \
      __builtin_fabsf(WrapAngle((angle) - (sideAngle))) < 0.0001f) &&                    \
     __builtin_fabsf(WrapAngle((angle) - (sideAngle))) < ON_OFF_HALF_PI)

// The on/off camera controller's per-frame update (camera controller slot, run by UpdateCamera
// while an on/off object's controller is on top): the camera follows a rail (a curve, a circle or
// the object's own frame) from one of its two sides or turns freely round the look point. It
// blends the target's point, lets the second stick turn the camera (its button turns it to the
// target's heading), otherwise drifts the angle toward a side, then places the camera, keeps it
// out of the geometry and aims it.
void UpdateOnOffCameraController(OnOffCameraController* self, CameraPlacement* placement, PadRecord* pad, f32 dt)
{
    f32 step;
    // The step the stick turns by: the scaled game step when D_0026FA64 is set, else the clock's
    // real step.
    if (D_0026FA64 != 0) {
        step = g_gameClock.dt;
    } else {
        step = g_gameClock.step;
    }
    Camera* cam = self->owner;
    OnOffObject* object = (OnOffObject*)self->ptr;
    Player* target = (Player*)cam->stack[0].target;
    s32 allowedModes;
    s32 holdEnabled;
    s32 limitEnabled;
    // What the object allows: the rail's two sides and free turning (orbitFlags), the hold and
    // the limit drifts; without an object, free turning only.
    if (object != 0) {
        allowedModes = object->orbitFlags;
        holdEnabled = object->holdEnabled;
        limitEnabled = object->limitEnabled;
    } else {
        limitEnabled = 0;
        allowedModes = ON_OFF_CAMERA_MODE_FREE;
        holdEnabled = 0;
    }
    // The rail angle and the point the camera looks at, its look offset sprung toward the
    // player's look point while only the player's tracking offset moves.
    ComputeOnOffCameraHeading(self, placement);
    OnOffCameraBlock* block = (OnOffCameraBlock*)GetOnOffObjectBlock(object);
    Vec4 blended;
    Vec4 lookPoint;
    BlendOnOffCameraPoint(block, placement, &blended, object);
    if (target == g_player && target->cameraSpringMode == CAMERA_SPRING_POSITION_ONLY) {
        Vec4 goal;
        Vu0::Q(goal) = Vu0::Sub(Vu0::Q(target->cameraLookPoint), Vu0::Q(blended));
        SpringCameraVector(g_camera, &g_camera->lookOffset, &g_camera->lookVelocity, &goal, 8.0f, -6.0f, dt);
    }
    Vu0::Q(lookPoint) = Vu0::Add(Vu0::Q(blended), Vu0::Q(g_camera->lookOffset));
    // The free turn fades out while the placement's flag 1 is set.
    self->turnScale = ApproachValueWithRamp(self->turnScale, (placement->pose.flags & 1) ? 0.0f : block->turnRate, dt, &g_onOffCameraFadeRamp, 0);
    self->holdStartTime = placement->pose.stampTime >? self->holdStartTime;
    Vec4 frame;
    Vec4 dir;
    Vec4 sidePos1;
    Vec4 sidePos2;
    f32 angle1, dist1, height1;
    f32 angle2, dist2, height2;
    // The camera places of the rail's two sides, as angle, distance and height around the look
    // point; with a cylindrical frame the frame's angle moves by at most its step limit.
    if (object != 0 && (allowedModes & ON_OFF_CAMERA_MODE_SIDES)) {
        PlaceOnOffCameraFrame(object, &blended, &frame, &dir);
        if (object->usesCylindricalFrame != 0) {
            ConvertOffsetToCylindrical(&frame, (Vec4*)&g_zeroVector, &frame.x, &frame.y, &frame.z);
            if (self->active == 0) {
                frame.x += ClampToMagnitude(WrapAngle(self->frameAngle - frame.x), *(f32*)&object->frameAngleStepLimit);
            }
            self->frameAngle = frame.x;
        }
        if (allowedModes & ON_OFF_CAMERA_MODE_SIDE_1) {
            PlaceOnOffCameraOrbit(object->orbitAngle, object->cameraBlock.distance, object, &frame.x,
                                  object->cameraBlock.orbitPoly, object->cameraBlock.orbitRange, ON_OFF_CAMERA_MODE_SIDE_1, &sidePos1);
            ConvertOffsetToCylindrical(&sidePos1, &lookPoint, &angle1, &dist1, &height1);
        }
        if (object->orbitFlags & ON_OFF_CAMERA_MODE_SIDE_2) {
            PlaceOnOffCameraOrbit(object->orbitAngle, object->cameraBlock.distance, object, &frame.x,
                                  object->cameraBlock.orbitPoly, object->cameraBlock.orbitRange, ON_OFF_CAMERA_MODE_SIDE_2, &sidePos2);
            ConvertOffsetToCylindrical(&sidePos2, &lookPoint, &angle2, &dist2, &height2);
        }
    }
    // A fresh start turns freely. A snap picks the mode: a given angle or the target's heading
    // turns freely; otherwise the side whose angle is nearer the target's heading.
    if (self->active != 0) {
        self->mode = ON_OFF_CAMERA_MODE_FREE;
    }
    if (cam->snapping != 0) {
        if (cam->hasSnapValue != 0) {
            self->mode = ON_OFF_CAMERA_MODE_FREE;
            self->angle = cam->snapValue;
        } else if (!(allowedModes & ON_OFF_CAMERA_MODE_SIDES)) {
            self->mode = ON_OFF_CAMERA_MODE_FREE;
            self->angle = placement->pose.heading;
        } else if (!(allowedModes & ON_OFF_CAMERA_MODE_SIDE_2)) {
            self->mode = ON_OFF_CAMERA_MODE_SIDE_1;
        } else if (allowedModes & ON_OFF_CAMERA_MODE_SIDE_1) {
            f32 headingToSide1 = WrapAngle(angle1 - placement->pose.heading);
            f32 headingToSide2 = WrapAngle(angle2 - placement->pose.heading);
            if (__builtin_fabsf(headingToSide1) < __builtin_fabsf(headingToSide2)) {
                self->mode = ON_OFF_CAMERA_MODE_SIDE_1;
            } else {
                self->mode = ON_OFF_CAMERA_MODE_SIDE_2;
            }
        } else {
            self->mode = ON_OFF_CAMERA_MODE_SIDE_2;
        }
        self->holdStartTime = g_gameClock.time;
        self->lastTurnTime = g_gameClock.time - ON_OFF_CAMERA_TURN_DELAY;
    }
    // A side the object does not allow falls back to free turning.
    if ((self->mode & allowedModes) == 0 && ON_OFF_CAMERA_MODE_START < self->mode && self->mode < ON_OFF_CAMERA_MODE_SIDES) {
        self->mode = ON_OFF_CAMERA_MODE_FREE;
    }
    Vec4 lead;
    // The lead that turns the camera: toward the look-at object (flat), its length a clamped
    // quadratic of the distance, or the placement's direction.
    if (object != 0 && object->lookAtObject != 0) {
        Vec4 toObject;
        Vu0::Q(toObject) = Vu0::Sub(Vu0::Q((object->lookAtObject)->worldPos), Vu0::Q(placement->pose.position));
        toObject.z = 0.0f;
        const u128& zero = Vu0::Q(g_zeroVector);
        Vu0::Vec flat = Vu0::Vec::Of(toObject);
        Vu0::Vec length = Vu0::Length(flat);
        if (Vu0::ToFloat(length) < 0.0001f) {
            Vu0::Set(toObject, zero);
        } else {
            Vu0::Set(toObject, Vu0::DivX(flat, length).q);
        }
        f32 distance = Vu0::ToFloatMoved(length);
        f32* poly = (f32*)&object->lookOffsetCurve;
        f32 value = poly[0] + distance * (poly[1] + distance * poly[2]);
        f32 leadLength = ((ValueRange*)&object->lookOffsetRange)->Clamp(value);
        Vu0::Set(lead, Vu0::MulX(Vu0::Vec::Of(toObject).q, Vu0::Scalar(leadLength)));
    } else {
        lead = placement->pose.dir;
    }
    f32 angle = self->angle;
    // The second stick: its button (R3) turns the camera to the target's heading; moving it
    // turns the camera by hand (or carries on a turn to that heading). Both play sound 3 [inference:
    // the camera turn sound] and skip the drift.
    if ((pad->flags & PAD_BUTTON_R3) && (allowedModes & ON_OFF_CAMERA_MODE_FREE)) {
        ClearPadPressedBits(pad, PAD_BUTTON_R3);
        StartSoundEffect(3, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        self->turningToGoal = 1;
        self->goalAngle = WrapAngle(placement->pose.heading);
        self->lastTurnTime = g_gameClock.time;
        self->userTurned = 1;
    } else if (!(pad->flags & PAD_BUTTON_R3) && (allowedModes & ON_OFF_CAMERA_MODE_FREE) &&
               (0.0f < pad->secondStickMagnitude || self->angleVelocity != 0.0f || self->turningToGoal != 0)) {
        if (self->mode != ON_OFF_CAMERA_MODE_FREE) {
            StartSoundEffect(3, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
        }
        if (0.0f < pad->secondStickMagnitude) {
            self->turningToGoal = 0;
        }
        if (self->turningToGoal != 0) {
            angle = ApproachAngleClampingVelocity(self->angle, self->angleVelocity, self->goalAngle, step, &g_onOffCameraAngleRamp, &self->angleVelocity);
            if (angle == self->goalAngle) {
                self->turningToGoal = 0;
            }
        } else {
            // The turn speed follows the stick squared (keeping its sign), changing by at most
            // the step rate per second.
            f32 stickX = pad->secondStickX;
            f32 maxChange = g_onOffCameraStepRate[0] * step;
            f32 velocity = self->angleVelocity;
            f32 lo = velocity - maxChange;
            f32 hi = velocity + maxChange;
            f32 wanted = stickX * __builtin_fabsf(stickX) * g_onOffCameraAimGain;
            f32 newVelocity = (wanted < lo) ? lo : ((hi < wanted) ? hi : wanted);
            self->angleVelocity = newVelocity;
            angle = WrapAngle(self->angle + newVelocity * step);
        }
        self->mode = ON_OFF_CAMERA_MODE_FREE;
        self->lastTurnTime = g_gameClock.time;
        self->userTurned = 1;
    } else if (self->mode == ON_OFF_CAMERA_MODE_FREE) {
        // Free turning: the camera swings round with the lead's sideways part (about the object's
        // or the placement's turn axis), less as the stick tilts and just after a turn by hand;
        // with a rail it drifts toward a side.
        Vec4 stick;
        Vu0::Vec stickVector;
        stickVector.q = Vu0::FromFloats(pad->stickX, pad->stickY, 0.0f);
        *(Vu0::Vec*)&stick = stickVector;
        *(Vu0::Vec*)&stick = Vu0::NormalizeOr(Vu0::Vec::Of(stick), Vu0::Vec::Of(g_unitXVector));
        Vec4 toCam;
        Vu0::Q(toCam) = Vu0::Sub(Vu0::Q(lookPoint), Vu0::Q(cam->position));
        toCam.z = 0.0f;
        const u128& unitX = Vu0::Q(g_unitXVector);
        Vu0::Vec flat = Vu0::Vec::Of(toCam);
        Vu0::Vec length = Vu0::Length(flat);
        if (Vu0::ToFloat(length) < 0.0001f) {
            Vu0::Set(toCam, unitX);
        } else {
            Vu0::Set(toCam, Vu0::DivX(flat, length).q);
        }
        f32 camDistance = Vu0::ToFloat(length);
        s32 turnAxis;
        if (object == 0 || (turnAxis = object->axisMode) == -1) {
            turnAxis = placement->pose.turnAxis;
        }
        // Axis 0: across the view; axis 1: along it.
        Vec4 axis;
        switch (turnAxis) {
        case 0:
            Vu0::Q(axis) = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(toCam));
            break;
        case 1:
            axis = toCam;
            break;
        }
        f32 turn = ClampToMagnitude(Vu0::ToFloat(Vu0::Dot(Vu0::Q(lead), Vu0::Q(axis))) / camDistance, g_onOffCameraTurnLimit) * self->turnScale;
        f32 stickY = stick.y;
        turn *= ((ValueRange*)g_onOffCameraTurnTiltLimits)->Clamp(g_onOffCameraTurnTiltCoefficients[0] + stickY * (g_onOffCameraTurnTiltCoefficients[1] + stickY * g_onOffCameraTurnTiltCoefficients[2]));
        f32 sinceTurn = g_gameClock.time - self->lastTurnTime;
        turn *= g_unitRange.Limit(g_onOffCameraTurnBlendCoefficients[0] + sinceTurn * (g_onOffCameraTurnBlendCoefficients[1] + sinceTurn * g_onOffCameraTurnBlendCoefficients[2]));
        f32 freeAngle = WrapAngle(angle + turn * dt);
        if (!(allowedModes & ON_OFF_CAMERA_MODE_SIDES)) {
            angle = freeAngle;
        } else {
            // The side the camera drifts toward and how strongly: the rail's only frame, the player's
            // own object (weight 3), the current side, or by how the target faces along the rail.
            f32 weight;
            f32 goal;
            if (object->curve == 0 && object->orbitsPoint == 0) {
                weight = 1.0f;
                goal = angle1;
            } else if (target == g_player && object == target->ownOnOffObject) {
                weight = 3.0f;
                goal = angle1;
            } else if (self->mode == ON_OFF_CAMERA_MODE_SIDE_1) {
                weight = 1.0f;
                goal = angle1;
            } else if (self->mode == ON_OFF_CAMERA_MODE_SIDE_2) {
                weight = 1.0f;
                goal = angle2;
            } else {
                // Facing along the rail (its tangent) weighs most; a rolling player faces where it moves.
                Vec4 forward;
                Mat3 unusedBasis; // never used, but retail's frame has room for it
                if (target == g_player && target->state == PLAYER_STATE_ROLL) {
                    forward = target->velocity;
                } else {
                    forward = target->worldRot.r[0];
                }
                forward.z = 0.0f;
                Vu0::Set(forward, Vu0::NormalizeOr(Vu0::Vec::Of(forward).q, Vu0::Q(g_unitXVector)));
                TransformDirectionBetweenFrames(object, 0, &dir, &dir);
                f32 facing = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(forward).q, Vu0::Vec::Of(dir).q));
                weight = facing * facing * (3.0f - __builtin_fabsf(facing));
                if (!(allowedModes & ON_OFF_CAMERA_MODE_SIDE_2)) {
                    goal = angle1;
                } else if (0.0f < facing) {
                    goal = angle1;
                } else {
                    goal = angle2;
                }
            }
            // How fast it drifts: with the lead's flat length (full speed at 200 units while sneaking,
            // else 600), times the block's follow speed; the limit and hold drifts give a least speed
            // once their delays ramp in.
            f32 speed;
            if (g_player != 0) {
                if (g_player->state == PLAYER_STATE_CONTEXT && g_player->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
                    f32 one = 1.0f;
                    speed = one <? Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(lead), Vu0::Q(lead)))) * 0.005f;
                } else {
                    f32 one = 1.0f;
                    speed = one <? Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(lead), Vu0::Q(lead)))) * 0.0016666667f;
                }
            } else {
                speed = 0.0f;
            }
            speed *= block->followSpeed;
            if (limitEnabled != 0) {
                f32 sinceHold = g_gameClock.time - (self->holdStartTime + ON_OFF_CAMERA_HOLD_DELAY);
                f32 sinceTurnDelay = g_gameClock.time - (self->lastTurnTime + ON_OFF_CAMERA_TURN_DELAY);
                f32 ramp = object->limitRampTime;
                f32 limitSpeed = 0.0f;
                if (0.0f < ramp) {
                    limitSpeed = ClampToRange(&g_unitRange, sinceHold / ramp);
                    limitSpeed *= ClampToRange(&g_unitRange, sinceTurnDelay / object->limitRampTime);
                } else if (0.0f < sinceHold && 0.0f < sinceTurnDelay) {
                    limitSpeed = 1.0f;
                }
                limitSpeed *= object->limitSpeed;
                if (speed * weight < limitSpeed) {
                    weight = 1.0f;
                    speed = limitSpeed;
                }
            }
            if (holdEnabled != 0 && self->userTurned == 0) {
                f32 holdRamp;
                if (0.0f < object->holdRampTime) {
                    holdRamp = ClampToRange(&g_unitRange, (g_gameClock.time - object->stateChangeTime) / object->holdRampTime);
                } else {
                    holdRamp = 1.0f;
                }
                f32 holdSpeed = holdRamp * object->holdSpeed;
                if (speed * weight < holdSpeed) {
                    weight = 1.0f;
                    speed = holdSpeed;
                }
            }
            // Drift toward the goal angle within a ramped speed (unless the free turn gets nearer),
            // blended with the free turn by weight; reaching a side's angle settles on that side.
            RampProfile driftProfile;
            driftProfile.maxSpeed = g_onOffCameraAngleProfileScales[0] * speed;
            driftProfile.endSpeed = g_onOffCameraAngleProfileScales[1] * speed;
            driftProfile.rampTime = g_onOffCameraAngleProfileScales[2];
            f32 driftAngle = ApproachAngleWithRamp(angle, WrapAngle(angle + WrapAngle(goal - angle)), dt, &driftProfile, 0);
            f32 driftMiss = __builtin_fabsf(WrapAngle(goal - driftAngle));
            if (__builtin_fabsf(WrapAngle(goal - freeAngle)) < driftMiss) {
                driftAngle = freeAngle;
            }
            f32 freeStep = WrapAngle(freeAngle - angle);
            f32 driftStep = WrapAngle(driftAngle - angle);
            angle = WrapAngle(angle + (1.0f - weight) * freeStep + weight * driftStep);
            if (self->active == 0) {
                if ((allowedModes & ON_OFF_CAMERA_MODE_SIDE_1) && ON_OFF_HAS_REACHED_SIDE(self->angle, self->lastAngle1, angle, angle1)) {
                    self->mode = ON_OFF_CAMERA_MODE_SIDE_1;
                    self->userTurned = 1;
                } else if ((allowedModes & ON_OFF_CAMERA_MODE_SIDE_2) && ON_OFF_HAS_REACHED_SIDE(self->angle, self->lastAngle2, angle, angle2)) {
                    self->mode = ON_OFF_CAMERA_MODE_SIDE_2;
                    self->userTurned = 1;
                }
            }
        }
    }
    f32 placeAngle, placeDist, placeHeight;
    f32 aimX;
    f32 aimY;
    // Where to place the camera and the screen point to aim at (mirrored on side 2): at a side's
    // place, or when turning freely at the block's place (without a rail) or a smooth blend of the
    // two sides' places by angle.
    switch (self->mode) {
    case ON_OFF_CAMERA_MODE_SIDE_1:
        placeAngle = angle1;
        placeDist = dist1;
        placeHeight = height1;
        aimX = block->screenOffsetX;
        aimY = block->screenOffsetY;
        break;
    case ON_OFF_CAMERA_MODE_SIDE_2:
        placeAngle = angle2;
        placeDist = dist2;
        placeHeight = height2;
        aimX = -block->screenOffsetX;
        aimY = block->screenOffsetY;
        break;
    case ON_OFF_CAMERA_MODE_FREE:
        placeAngle = angle;
        if (!(allowedModes & ON_OFF_CAMERA_MODE_SIDES)) {
            placeDist = __builtin_fabsf(block->distance);
            placeHeight = block->orbitPoly[8];
            aimX = block->screenOffsetX;
            aimY = block->screenOffsetY;
        } else {
            f32 blend;
            if (!(allowedModes & ON_OFF_CAMERA_MODE_SIDE_2)) {
                blend = 1.0f;
            } else if ((allowedModes & ON_OFF_CAMERA_MODE_SIDE_1) == 0) {
                blend = 0.0f;
            } else {
                // Unwrap the side angles so the camera's angle lies between them, then ease
                // (smoothstep) from side 2 to side 1.
                if (angle1 > self->angle && angle2 > self->angle) {
                    if (angle2 < angle1) {
                        angle1 -= ON_OFF_TWO_PI;
                    } else {
                        angle2 -= ON_OFF_TWO_PI;
                    }
                } else if (angle1 < self->angle && angle2 < self->angle) {
                    if (angle1 < angle2) {
                        angle1 += ON_OFF_TWO_PI;
                    } else {
                        angle2 += ON_OFF_TWO_PI;
                    }
                }
                blend = (self->angle - angle2) / (angle1 - angle2);
                blend = blend * blend * (3.0f - (blend + blend));
            }
            f32 otherBlend = 1.0f - blend;
            f32 screenOffsetX = block->screenOffsetX;
            placeDist = blend * dist1 + otherBlend * dist2;
            placeHeight = blend * height1 + otherBlend * height2;
            aimX = blend * screenOffsetX + otherBlend * -screenOffsetX;
            aimY = block->screenOffsetY;
        }
        break;
    }
    // Spring the distance and height toward the place, unless snapping.
    if (cam->snapping == 0) {
        self->distanceVelocity = (block->springDamping * g_cameraAimSpringDamping * dt + 1.0f) * self->distanceVelocity + (placeDist - self->distance) * block->springStiffness * g_cameraAimSpringStiffness * dt;
        placeDist = self->distance + self->distanceVelocity * dt;
        self->heightVelocity = (block->springDamping * g_cameraAimSpringDamping * dt + 1.0f) * self->heightVelocity + (placeHeight - self->height) * block->springStiffness * g_cameraAimSpringStiffness * dt;
        placeHeight = self->height + self->heightVelocity * dt;
    } else {
        self->distanceVelocity = self->heightVelocity = 0.0f;
    }
    Vec4 offset;
    ComputePolarOffset((Vec3*)&offset, placeAngle, placeDist, placeHeight);
    Vec4 pos;
    Vu0::Set(pos, Vu0::Add(Vu0::Q(lookPoint), Vu0::Q(offset)));
    // Keep the camera out of the geometry: on a snap find a free angle, otherwise push it out.
    if (object == 0 || object->skipsGeometryPush == 0) {
        if (cam->snapping != 0) {
            if (cam->hasSnapValue == 0) {
                FindFreeOnOffCameraAngle(self, &lookPoint, &pos, &pos);
            }
        } else if (g_onOffCameraPushDisabled == 0) {
            PushCameraOutOfGeometry(cam, (Quad16*)&self->placedPosition, (Quad16*)&pos, &pos);
        }
    }
    // Keep the place, aim the camera from beyond the near distance, fade the parts in the way and
    // check the target stays in sight.
    ConvertOffsetToCylindrical(&pos, &lookPoint, &placeAngle, &placeDist, &placeHeight);
    self->placedPosition = pos;
    ComputePolarOffset((Vec3*)&offset, placeAngle, placeDist, placeHeight);
    u128 offsetLength = Vu0::Length(Vu0::Q(offset));
    f32 length = Vu0::ToFloatMoved(offsetLength);
    Vu0::Q(pos) = Vu0::Add(Vu0::Q(lookPoint), Vu0::MulX(Vu0::Q(offset), Vu0::Scalar((length + cam->nearDistance) / length)));
    AimCameraAtPointWithSpring(cam, &lookPoint, &pos, aimX, aimY);
    self->angle = placeAngle;
    self->distance = placeDist;
    self->height = placeHeight;
    self->lastAngle1 = angle1;
    self->lastAngle2 = angle2;
    FadeCameraObstructingParts(cam);
    self->active = 0;
    FindFreeOnOffCameraScreenSpan(self, &lookPoint);
}

// Checks whether the camera can see five probe points around the target; when it has not for
// longer than g_onOffCameraRetryDelay it queues a camera snap. Run at the end of each controller
// update. Skipped (counting as seen) while pad select flag 2 is set, and skipped while the object
// keeps the camera where it is, the push is off or the camera was seen within the cooldown.
void FindFreeOnOffCameraScreenSpan(CameraController* self, Vec4* center)
{
    Vec4 lo;
    Vec4 hi;
    Vec4 nearPoint;
    Vec4 probes[5];
    Mat3 basis;
    s32 count;
    Collider** list;
    f32 spanEnd;
    u32 i;
    OnOffCameraController* controller = (OnOffCameraController*)self;
    Camera* cam = (Camera*)self->owner;
    Collider* target = (Collider*)cam->stack[0].target;
    if (g_padSelectFlags & 2) {
        controller->lastMoveTime = g_gameTime;
        return;
    }
    if (self->ptr != 0 && ((OnOffObject*)self->ptr)->skipsGeometryPush != 0) {
        return;
    }
    if (g_onOffCameraPushDisabled != 0) {
        return;
    }
    if (g_gameClock.time - controller->lastMoveTime < g_onOffCameraMoveCooldown) {
        return;
    }
    // Five probe points around the target in a frame facing the camera, and the box around them and
    // the camera (retail grows the box's top from its bottom, not from the top so far).
    lo = hi = *(Vec4*)cam->position;
    *(Vu0::Vec*)&basis.r[2] = Vu0::Vec::Of(g_unitZVector);
    Vu0::Vec side = Vu0::NormalizeOr(Vu0::Cross(Vu0::Vec::Of(g_unitZVector), Vu0::Sub(Vu0::Vec::Of(target->worldPos), Vu0::Vec::Of(cam->position))), Vu0::Vec::Of(g_unitXVector));
    *(Vu0::Vec*)&basis.r[1] = side;
    *(Vu0::Vec*)&basis.r[0] = Vu0::Cross(Vu0::Vec::Of(basis.r[2]), side);
    for (i = 0; i < 5; i++) {
        Vu0::Vec probe = Vu0::Add(Vu0::Vec::Of(target->worldPos), Vu0::Rotate(basis, Vu0::Vec::Of(g_onOffCameraProbeOffsets[i])));
        *(Vu0::Vec*)&lo = Vu0::Min(Vu0::Vec::Of(lo), probe);
        *(Vu0::Vec*)&hi = Vu0::Max(Vu0::Vec::Of(lo), probe);
        *(Vu0::Vec*)&probes[i] = probe;
    }
    PushBackMemoryMark();
    GatherCollidersInBox(g_currentWorld, 0, &lo, &hi, (s32 (*)(void*, Collider*))HasColliderSecondTree, 0, &count, &list);
    // In sight while any probe has a free line to the camera's near plane; out of sight too long,
    // the camera snaps.
    for (i = 0; i < 5; i++) {
        ProjectPointToCamera(cam, &probes[i], (f32*)&nearPoint);
        nearPoint.z = cam->nearDistance;
        UnprojectCameraPoint(cam, (f32*)&nearPoint, &nearPoint);
        if (FindFirstFreeSpan(count, list, &probes[i], &nearPoint, 0.0f, 0, &spanEnd) != 0 && 1.0f <= spanEnd) {
            controller->lastMoveTime = g_gameClock.time;
            break;
        }
    }
    PopBackMemoryMark();
    if (g_onOffCameraRetryDelay < g_gameClock.time - controller->lastMoveTime) {
        QueueCameraSnap(cam);
    }
}

// The weight of a push-out candidate: its own value (FindFreeOnOffCameraAngle's measure).
f32 GetSpanCandidateValue(void* context, void* ignoredA, void* ignoredB, SpanCandidate* candidate)
{
    return candidate->value;
}

// Looks for a camera position that sees the target through free space (run on a camera snap that
// gives no angle): from a free point near the target it checks the line to the wanted position
// among the colliders in the box, and when that is blocked tries angles around the look point
// from (alternating sides, up to half a turn) to pick the best scoring one, turning the camera
// free; the position is then pushed out of the geometry into *out.
void FindFreeOnOffCameraAngle(CameraController* self, Vec4* from, Vec4* wanted, Vec4* out)
{
    Vec4 lo;
    Vec4 hi;
    Vec4 freePoint;
    Vec4 best;
    s32 count;
    Collider** list;
    f32 spanLo;
    f32 spanHi;
    f32 wantedAngle;
    f32 wantedDistance;
    f32 wantedHeight;
    Camera* cam = (Camera*)self->owner;
    Collider* target = (Collider*)cam->stack[0].target;
    PushBackMemoryMark();
    Vu0::Q(lo) = Vu0::Min(Vu0::Q(*from), Vu0::Min(Vu0::Q(*wanted), Vu0::Q(target->worldPos)));
    Vu0::Q(hi) = Vu0::Max(Vu0::Q(*from), Vu0::Max(Vu0::Q(*wanted), Vu0::Q(target->worldPos)));
    GatherCollidersInBox(g_currentWorld, 0, &lo, &hi, (s32 (*)(void*, Collider*))HasColliderSecondTree, 0, &count, &list);
    // A free point near the target to look from, and how far the line to the wanted place stays
    // free.
    FindNearestFreePointAround(count, list, &target->worldPos, &freePoint, 500.0f);
    FindFirstFreeSpan(count, list, &freePoint, wanted, 0.0f, &spanLo, &spanHi);
    if (spanHi < 1.0f) {
        Vec4 offset;
        Vec4 candidate;
        Vec4 bestFree;
        ((OnOffCameraController*)self)->mode = ON_OFF_CAMERA_MODE_FREE;
        ConvertOffsetToCylindrical(wanted, from, &wantedAngle, &wantedDistance, &wantedHeight);
        f32 bestScore = 3.40282347e+38f;
        f32 angle = 0.0f;
        f32 next;
        // Blocked: try angles alternately either side, widening by pi/11 (about 16 degrees), each
        // scored by its blocked part times its angle plus 0.15 pi (27 degrees); keep the free part
        // of the best line, and stop once no wider angle can score better.
        do {
            ComputePolarOffset((Vec3*)&offset, wantedAngle + angle, wantedDistance, wantedHeight);
            Vu0::Q(candidate) = Vu0::Add(Vu0::Q(*from), Vu0::Q(offset));
            FindFirstFreeSpan(count, list, &freePoint, &candidate, 0.0f, &spanLo, &spanHi);
            f32 score = (1.25f - spanHi) * (__builtin_fabsf(angle) + 0.47123894f);
            if (score < bestScore) {
                bestScore = score;
                Vu0::Q(bestFree) = Vu0::MulXSum(Vu0::Q(freePoint), Vu0::Scalar(1.0f - spanHi), Vu0::Q(candidate), Vu0::Scalar(spanHi));
            }
            next = -angle;
            if (angle <= 0.0f) {
                next = next + 0.28559935f;
            }
            angle = next;
            if (bestScore < (__builtin_fabsf(next) + 0.47123894f) * 0.25f) {
                break;
            }
        } while (next < ON_OFF_PI);
        best = bestFree;
    } else {
        Vu0::Q(best) = Vu0::MulXSum(Vu0::Q(freePoint), Vu0::Scalar(1.0f - spanHi), Vu0::Q(*wanted), Vu0::Scalar(spanHi));
    }
    // Push the result out of the geometry, and back halfway along any blocked part.
    ComputeConstrainedPushOut(cam, count, list, (MeshHitWeigh)GetSpanCandidateValue, cam->nearClearance, cam->nearClearance, &best, &best, out);
    FindFirstFreeSpan(count, list, &best, out, 0.0f, &spanLo, &spanHi);
    if (spanHi != 1.0f) {
        f32 blend = (spanLo + spanHi) * 0.5f;
        Vu0::Q(*out) = Vu0::MulXSum(Vu0::Q(best), Vu0::Scalar(1.0f - blend), Vu0::Q(*out), Vu0::Scalar(blend));
    }
    PopBackMemoryMark();
}

// Sets one of a node's two children from its index in the table, -1 for none.
static inline void SetLink(MeshLink* link, s32 which, MeshLink* links, s32 index)
{
    if (index == -1) {
        link->next[which] = 0;
    } else {
        link->next[which] = &links[index];
    }
}

// Reads a face tree from a stream (an object's load method calls it): a table of points (a float
// and a vector each) and a table of links between them (a point and two child link ids, laid out
// as FaceTreeNode), allocated from front memory; gives the counts and tables through the four out
// pointers.
void ReadMeshTables(void* stream, void* nOut, void* pointsOut, void* mOut, void* linksOut)
{
    BufferedStream* buffered = (BufferedStream*)stream;
    s32 pointCount = ReadBufferedU16(buffered);
    MeshPoint* points = (MeshPoint*)AllocateFrontMemory(pointCount * sizeof(MeshPoint));
    for (s32 i = 0; i < pointCount; i++) {
        points[i].f = ReadBufferedFloat(buffered);
        ReadBufferedVector3(buffered, &points[i].v);
    }
    s32 linkCount = ReadBufferedU16(buffered);
    MeshLink* links = (MeshLink*)AllocateFrontMemory(linkCount * sizeof(MeshLink));
    for (s32 i = 0; i < linkCount; i++) {
        MeshLink* link = &links[i];
        link->point = &points[ReadBufferedU16(buffered)];
        SetLink(link, 0, links, ReadBufferedS16(buffered));
        SetLink(link, 1, links, ReadBufferedS16(buffered));
    }
    *(s32*)nOut = pointCount;
    *(MeshPoint**)pointsOut = points;
    *(s32*)mOut = linkCount;
    *(MeshLink**)linksOut = links;
}

ASM_FUNC(func_001E4DC0);

// The request starts empty: no key, no flags and no arrival point.
WorldLoadRequest::WorldLoadRequest()
{
    key = 0;
    flags = 0;
    arrivalKeyB = arrivalKeyA = -1;
    FillMemory(&current, 0, sizeof(current));
}

WorldLoadRequest g_worldLoadRequest;

// Records a world load request (key, two arguments and flags) unless one is already pending.
void QueueWorldLoad(WorldLoadRequest* self, WorldKeyBlock* key, s32 arrivalKeyA, s32 arrivalKeyB, s32 flags)
{
    if (self->state == 0) {
        self->state = 1;
        self->key = key;
        self->arrivalKeyA = arrivalKeyA;
        self->arrivalKeyB = arrivalKeyB;
        self->flags = flags;
    }
}

// Carries out a queued world load: loads the requested world (a key block), if any, opening its
// sector stream, resetting the old world and building the new one from the stream under a load
// progress display, and saving to the memory card when the level changed and the autosave notice
// has been seen; then settles the world (the camera, sound, the arrival point, the assist
// controller, the captions and contacts). A request without sectors, or whose stream does not
// open, skips to the end, which always restores the volume channels, gives the screen back and
// clears the request state. The gotos stay: the load as an inline helper returning whether to
// settle, or a settle flag, both compile to longer code.
void RunPendingWorldLoad(WorldLoadRequest* self)
{
    KeyId key;
    WorldKeyBlock requested;
    LoadProgress progress;
    U32P progressColor1, progressColor2, progressColor3, progressColor4;
    OwnedStream stream;
    SetScreenOwner(WORLD_LOAD_SCREEN_OWNER);
    if (self->key != 0) {
        ClearKeyId(&key);
        requested = *self->key;
        self->key = 0;
        // The world's sectors, each word kept XORed with another word of the block; no sectors, no
        // load.
        key.second = requested.w[1] ^ requested.w[7];
        key.first = requested.w[0] ^ requested.w[5];
        if (key.second == 0) goto end;
        {
            WorldKeyBlock* currentKey = &self->current;
            // Read the new world under a load progress display (its four colours [inference]):
            // reset the old one, enter the level and load the world record.
            s32 isNewLevel = !SameWorldKey::Of(&requested, currentKey);
            progressColor1.v = 0x3F00;
            progressColor2.v = 0x3F3F3F;
            progressColor3.v = 0x3F3F;
            progressColor4.v = 0x3F;
            InitLoadProgress(&progress, &progressColor1, &progressColor2, &progressColor3, &progressColor4);
            InitBufferedStream(&stream, 0x340C00, g_packetBufferMemory, 6);
            stream.SetOwner(&progress);
            if (stream.owner != 0) BeginLoadProgress((LoadProgress*)stream.owner);
            if (OpenBufferedSectorStreamRange(&stream, &key) == 0) {
                DestroyBufferedStream(&stream, 2);
                goto end;
            }
            ResetWorldSubsystems(g_currentWorld);
            g_currentWorld = 0;
            ReadBufferedBlockHeader(isNewLevel, &stream);
            SetGameClockTime(&g_gameClock, 0.0f);
            SetPadSelectFlags(0x80);
            self->current = requested;
            EnterLevel((LevelInfo*)currentKey, self->flags);
            g_currentWorld = (World*)CreateTypedRecord(CLASS_WORLD, 0, 0, 3, -1);
            SetVolumeChannelFactor(0xA, 0, 0.0f);
            g_currentWorld->desc->load(g_currentWorld, &stream);
            CloseBufferedStream(&stream);
            if (stream.owner != 0) EndLoadProgress((LoadProgress*)stream.owner);
            // After a change of level, save automatically once the autosave notice has been seen.
            if (g_saveData->optionFlags & GAME_OPTION_AUTOSAVE_NOTICE_SEEN) {
                GameProgress* saved = g_memoryCard.image;
                if (saved != 0 && (saved->episodeIndex != g_saveData->episodeIndex || saved->levelIndex != g_saveData->levelIndex))
                    StartMemoryCardSave(&g_memoryCard);
            }
            DestroyBufferedStream(&stream, 2);
        }
    }
    // Settle the world: camera, sound, the arrival point, the assist controller, the captions and
    // contacts.
    ResetCamera(g_camera, 1);
    UpdateSoundEmitters();
    SetVolumeChannelFactor(0xA, 0, 1.0f);
    FindOrActivateSwitchedCollider(g_currentWorld, self->arrivalKeyA, self->arrivalKeyB);
    NotifyAssistControllerLoaded(&g_assistController);
    ResetCounter((Counter*)D_002623D8);
    RestoreSelectionCaptionCamera(&g_selectionCaption);
    UpdateWorldContacts(g_currentWorld, 0);
    UpdateCamera(g_camera, 0, g_frameStep);
    if (self->flags & WORLD_LOAD_FLAG_SHOW_LIVES) g_livesCaption.vt->show(&g_livesCaption);
    SetGameClockScale(1.0f);
end:
    ResetVolumeChannelFactors();
    SetVolumeChannelFactor(1, 1, g_currentWorld->volumeChannel1Factor);
    ClearScreenOwner(WORLD_LOAD_SCREEN_OWNER);
    self->state = 0;
}

// Reloads the level loaded last, at its default arrival point, after muting IOP volume channel 8.
// The mode picks what EnterLevel does on arrival: 0 keeps lives and charms, 2 resets
// them, 3 resets the whole session. Mode 1 restarts from the last checkpoint instead
// (StartScreenFadeFromFlagTable).
void ReloadLevel(s32 mode)
{
    s32 loadFlags;
    SetIopVolumeChannel8(0.0f);
    switch (mode) {
    case 0:
        loadFlags = 0;
        break;
    case 1:
        StartScreenFadeFromFlagTable(&g_flagTable);
        return;
    case 2:
        loadFlags = WORLD_LOAD_FLAG_RESET_LIVES;
        break;
    case 3:
        loadFlags = WORLD_LOAD_FLAG_NEW_SESSION;
        break;
    }
    QueueWorldLoad(&g_worldLoadRequest, &g_worldLoadRequest.current, -1, -1, loadFlags);
}
