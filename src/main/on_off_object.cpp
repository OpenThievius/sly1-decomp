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

// A point as TransformPointBetweenFrames writes it and IsPointInsideFaceTree tests it.
struct FacePoint {
    s32 v[4];
};

struct SpanCandidate { u8 pad[0x20]; f32 value; };

// The camera parameters of an on/off object, the 0x90 bytes at 0x2F0 (OnOffCameraBlock) that
// GetOnOffObjectBlock returns: only the floats the camera controller reads are named.
struct OnOffCameraParams {
    f32 distance;
    u8 pad04[0x2C];
    f32 height;
    u8 pad34[0x24];
    f32 screenOffsetX;
    f32 screenOffsetY;
    u8 pad60[0x4];
    f32 turnRate;
    f32 followSpeed;
    u8 pad6C[0x14];
    f32 springStiffness;
    f32 springDamping;
    u8 pad88[0x8];
};
struct OnOffCameraView {
    u8 pad00[0x0C];
    f32 angle;
    f32 distance;
    f32 height;
    s32 turningToGoal;
    f32 goalAngle;
    s32 mode;
    s32 active24;
    s32 userTurned;
    f32 angleVelocity;
    f32 lastTurnTime;
    f32 frameAngle;
    f32 lastAngle1;
    f32 lastAngle2;
    f32 holdStartTime;      // 0x40: the latest of the start, a snap and the target pose's stamp time;
                            // the limit branch ramps in from 0.75 s after it
    f32 turnScale;
    f32 distanceVelocity;
    f32 heightVelocity;
    Vec4 placedPosition;    // 0x50: where the camera was placed last, from which it is pushed out
                            // of geometry
    f32 lastMoveTime;       // 0x60: OnOffCameraController::lastMoveTime
};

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
// by t and, when an on/off object is given, moved by an orbit-style offset from it.
void BlendOnOffCameraPoint(void* block, CameraPlacement* placement, Vec4* out, OnOffObject* object)
{
    OnOffCameraBlock* b = (OnOffCameraBlock*)block;
    f32 t = b->trackedBlend;
    Vu0::Q(*out) = Vu0::MulXSum(Vu0::Q(placement->pose.position), Vu0::Scalar(1.0f - t), Vu0::Q(placement->trackedPosition), Vu0::Scalar(t));
    if (object != 0) {
        Vec4 x;
        OrbitPoly poly;
        Vec4 dir;
        poly.Clear();
        poly.f[1] = b->lookScaleX;
        poly.f[5] = b->lookScaleY;
        poly.f[9] = b->lookScaleZ;
        s32 saved = object->usesCylindricalFrame;
        object->usesCylindricalFrame = 0;
        PlaceOnOffCameraFrame(object, out, &x, &dir);
        PlaceOnOffCameraOrbit(object->orbitAngle, 0.0f, object, (f32*)&x, poly.f, g_onOffCameraOrbitLimits, 1, out);
        object->usesCylindricalFrame = saved;
    }
}

// Sets an on/off object's defaults: copies the default parameter block, 2.0 second ramp times,
// speeds 1.0, forced state -1 and flags.
void InitOnOffObject(OnOffObject* self)
{
    InitPlacedObject(self);
    self->cameraBlock = *(OnOffCameraBlock*)g_onOffObjectBlockDefaults;
    self->limitRampTime = 2.0f;
    self->limitSpeed = 1.0f;
    self->flags = (self->flags & 0xFFFFFCFFFFFFFFFFULL) | 0x10000000000ULL;
    self->holdRampTime = 2.0f;
    self->holdSpeed = 1.0f;
    self->axisMode = -1;
    self->lookOffsetCurve = *(OnOffQuad*)g_onOffObjectQuad450Default;
    {
        u8* src = (u8*)g_onOffObjectPackDefault;
        self->lookOffsetRange = *(OnOffPackedPair*)src;
    }
    self->forcedState = -1;
}

// Unregisters the placed object, switches it off and drops its queued calls.
void UnregisterOnOffObject(OnOffObject* self)
{
    UnregisterPlacedObject(self);
    SetOnOffObjectState(self, 0);
    RemoveQueuedCalls(self->world, 2, 0, self, -1, 0);
}

// Reads an on/off object: rotation, position, its mesh tables, then either a rail curve (created
// from an index, with its total length kept) or an own frame (rotation and position), and its
// property records.
void LoadOnOffObject(OnOffObject* self, void* stream)
{
    ReadBufferedRotation3((BufferedStream*)stream, &self->rot);
    ReadBufferedVector3((BufferedStream*)stream, &self->pos);
    const BaseObjectDescriptor* vt = self->desc;
    if (vt->recomputeFrame != 0) {
        vt->recomputeFrame(self);
    }
    ReadMeshTables(stream, &self->meshPointCount, &self->meshPoints, &self->meshLinkCount, &self->faceTree);
    s32 idx = ReadBufferedS8((BufferedStream*)stream);
    if (idx != -1) {
        PathCurve* curve = CreatePathCurve(idx);
        self->curve = curve;
        void (*load)(PathCurve*, BufferedStream*) = curve->vt->read;
        if (load != 0) {
            load(curve, (BufferedStream*)stream);
        }
        PathCurve* p = self->curve;
        self->lastCurveValue = p->lengths[p->count - 1];
    } else {
        ReadBufferedRotation3((BufferedStream*)stream, &self->fixedFrame);
        ReadBufferedVector3((BufferedStream*)stream, &self->frameOrigin);
        *(s32*)&self->lastCurveValue = 0;
    }
    self->orbitFlags = (self->curve != 0) ? 7 : 5;
    ReadPropertyRecords(self, stream);
}

// The object's start method: the placed object's.
void StartOnOffObject(OnOffObject* self)
{
    StartPlacedObject(self);
}

// Changes the state. On (1) pushes a camera controller and triggers script event 2; off (0) removes
// the camera controllers this object pushed and triggers event 3. Stamps the change time.
void SetOnOffObjectState(void* selfv, s32 state)
{
    OnOffObject* self = (OnOffObject*)selfv;
    if (self->onOffState == state) return;
    if (state != 0) {
        if (state != 1) {
            self->onOffState = state;
            goto tail;
        }
        Camera* base = g_camera;
        PushCameraController(base, self->controllerKindBase + 2, &base->onOffController, self->switchedCollider, self);
        TriggerScriptEvent(self, 2, 0, 0);
    } else {
        Camera* base = g_camera;
        RemoveCameraControllers(base, 8, -1, 0, 0, self);
        TriggerScriptEvent(self, 3, 0, 0);
    }
    self->onOffState = state;
tail:
    self->stateChangeTime = g_gameTime;
}

// Sets the forced state (-1 for none) and, if it changed, updates the state at once.
void SetOnOffObjectForcedState(void* selfv, s32 value)
{
    OnOffObject* self = (OnOffObject*)selfv;
    if (value == self->forcedState) return;
    self->forcedState = value;
    UpdateOnOffObjectState(self, 0, 0);
}

// Decides the on/off state from the active switched collider: forced state if set, else on while
// the collider's position is inside the object's face tree. A change of collider switches off
// first. While the player is in state 2 with the camera not snapping, and no forced state, it
// leaves the state as it is.
void UpdateOnOffObjectState(OnOffObject* self, s32 ignoredA, s32 ignoredB)
{
    FacePoint loc;
    void* p = GetActiveSwitchedCollider();
    if (p == 0) {
        return;
    }
    if (p != self->switchedCollider) {
        SetOnOffObjectState(self, 0);
        self->switchedCollider = p;
    }
    s32 st;
    if (self->forcedState == -1) {
        TransformPointBetweenFrames(0, self, &((PlacedObject*)p)->worldPos, (Vec4*)&loc);
        s32 r = IsPointInsideFaceTree((TreeNode03*)self->faceTree, &loc);
        st = (0u < (u32)r);
    } else {
        st = self->forcedState;
    }
    if (self->updatesInAir == 0 && p == (u8*)g_player && ((Player*)p)->state == 2 &&
        g_camera->snapping == 0) {
        if (self->forcedState == -1) {
            return;
        }
    }
    SetOnOffObjectState(self, st);
}

// Updates the placed object and, unless its forced state is 0, queues a state update.
void UpdateOnOffObject(OnOffObject* self, f32 dt)
{
    UpdatePlacedObject(self, dt);
    if (self->forcedState != 0) {
        AppendQueuedCall(self->world, (void*)(void (*)(OnOffObject*, s32, s32))UpdateOnOffObjectState, self, 0, 0);
    }
}

// The object's draw method: the placed object's.
void DrawOnOffObject(OnOffObject* self, void* camera, void* matrix)
{
    DrawPlacedObject(self, camera, matrix);
}

// Freezes or thaws the placed object; freezing also switches it off.
void SetOnOffObjectFrozen(OnOffObject* self, s32 p)
{
    SetPlacedObjectFrozen(self, p);
    if (p != 0) {
        SetOnOffObjectState(self, 0);
    }
}

// Sets the block's look-point scales: x and y to value, z to 1.
void SetOnOffObjectBlockValue(OnOffObject* self, f32 value) { self->cameraBlock.lookScaleY = value; self->cameraBlock.lookScaleZ = 1.0f; self->cameraBlock.lookScaleX = value; }

// Gives the eye point in the rail's local frame at the object's current rail angle (for a curve,
// a circle, or the object's own frame), and the rail's tangent direction in *dir.
void PlaceOnOffCameraFrame(OnOffObject* self, Vec4* eye, Vec4* out, Vec4* dir)
{
    Vec4 a;
    Vec4 b;
    Mat3 m;
    TransformPointBetweenFrames(0, self, eye, &a);
    if (self->curve != 0) {
        void (*fn)(PathCurve*, f32, Vec4*, Vec4*) = self->curve->vt->sampleAtLength;
        if (fn != 0) {
            fn(self->curve, self->orbitAngle, &b, dir);
        }
        BuildBasisFromXAndZHint(dir, &g_unitZVector, &m);
        Vu0::Q(*out) = Vu0::RotateTransposed(m, Vu0::Sub(Vu0::Q(a), Vu0::Q(b)));
    } else if (self->orbitsPoint != 0) {
        Vec4 p;
        ComputePolarOffset((Vec3*)&p, self->orbitAngle / self->orbitRadius, self->orbitRadius, 0.0f);
        Vu0::Q(b) = Vu0::Add(Vu0::Q(self->orbitCentre), Vu0::Q(p));
        u128 side = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(p));
        Vu0::Q(*dir) = Vu0::DivX(side, Vu0::Length(side));
        BuildBasisFromXAndZHint(dir, &g_unitZVector, &m);
        Vu0::Q(*out) = Vu0::RotateTransposed(m, Vu0::Sub(Vu0::Q(a), Vu0::Q(b)));
    } else {
        *dir = g_unitXVector;
        Vu0::Q(*out) = Vu0::RotateTransposed(*(Mat3*)(&self->fixedFrame), Vu0::Sub(Vu0::Q(a), Vu0::Q(*(Vec4*)(&self->frameOrigin))));
    }
}

// Gives in *out the camera point on an on/off object's rail: three coordinates from quadratic
// polynomials of x clamped to ranges, positioned on the rail (a curve, a circle of orbitRadius,
// or the object's own frame) at the angle plus or minus offset (mode 1 or 2 is the side), in the
// object's world frame.
void PlaceOnOffCameraOrbit(f32 angle, f32 offset, OnOffObject* self, f32* x, f32* poly, f32* range, s32 mode, Vec4* out)
{
    Vec4 v;
    Vec4 dir;
    Vec4 t;
    Mat3 m;
    Vec4 r;
    // The offset from the rail: each coordinate a quadratic of x clamped to its range; mode 2
    // mirrors it to the other side.
    s32 i = 2;
    f32* cursor = &v.x;
    do {
        f32 p = poly[0] + x[0] * (poly[1] + x[0] * poly[2]);
        f32 lo = range[0];
        f32 hi = range[1];
        if (p < lo) {
            p = lo;
        } else if (hi < p) {
            p = hi;
        }
        *cursor++ = p;
        x++;
        range += 2;
        poly += 4;
    } while (--i >= 0);
    if (mode == 2) {
        v.x = -v.x;
    }
    if (self->usesCylindricalFrame != 0) {
        ComputePolarOffset((Vec3*)&v, v.x, v.y, v.z);
    }
    // Placed on the rail at the angle moved by offset: in a curve's frame, round a circle, or in
    // the object's own frame.
    if (self->curve != 0) {
        f32 a;
        if (mode != 1) {
            a = angle - offset;
        } else {
            a = angle + offset;
        }
        void (*fn)(PathCurve*, f32, Vec4*, Vec4*) = self->curve->vt->sampleAtLength;
        if (fn != 0) {
            fn(self->curve, a, &t, &dir);
        }
        BuildBasisFromXAndZHint(&dir, &g_unitZVector, &m);
        Vu0::Q(r) = Vu0::Rotate(m, Vu0::Q(v));
    } else if (self->orbitsPoint != 0) {
        f32 period = self->orbitRadius * 6.2831855f;
        f32 a;
        if (mode != 1) {
            a = angle - offset;
        } else {
            a = angle + offset;
        }
        f32 wrapped = FloatRemainder(a, period);
        ComputePolarOffset((Vec3*)&t, wrapped / self->orbitRadius, self->orbitRadius, 0.0f);
        u128 side = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(t));
        Vu0::Q(t) = Vu0::Add(Vu0::Q(t), Vu0::Q(self->orbitCentre));
        Vu0::Q(dir) = Vu0::DivX(side, Vu0::Length(side));
        BuildBasisFromXAndZHint(&dir, &g_unitZVector, &m);
        Vu0::Q(r) = Vu0::Rotate(m, Vu0::Q(v));
    } else {
        v.x += offset;
        t = *(Vec4*)(&self->frameOrigin);
        Vu0::Q(r) = Vu0::Rotate(*(Mat3*)(&self->fixedFrame), Vu0::Q(v));
    }
    Vu0::Q(t) = Vu0::Add(Vu0::Q(t), Vu0::Q(r));
    TransformPointBetweenFrames(self, 0, &t, out);
}

// Starts the controller on an object: reads the target's placement, computes the blended point
// and, for a curved or circular rail, its angle, then stores the camera's angle, distance and
// height relative to it, snaps the camera when the object asks and applies the object's zoom
// override.
void ActivateOnOffCameraController(OnOffCameraController* self, OnOffObject* object)
{
    OnOffCameraView* view = (OnOffCameraView*)self;
    CameraPlacement place;
    Vec4 blended;
    Vec4 here;
    Vec4 sum;
    Vec4 polar;
    Camera* cam = self->owner;
    self->active = 1;
    self->ptr = object;
    void* target = cam->stack[0].target;
    void* block = GetOnOffObjectBlock(object);
    GetCameraTargetPlacement(cam, target, &place, 0.0f);
    BlendOnOffCameraPoint(block, &place, &blended, 0);
    // Find the rail angle for the target's point, then blend the point again for that angle.
    if (object != 0) {
        if (object->curve != 0) {
            TransformPointBetweenFrames(0, object, &blended, &here);
            void (*fn)(PathCurve*, Vec4*, VectorConstraint*, Vec4*, Vec4*, f32*, f32*) = object->curve->vt->findNearestPoint;
            if (fn != 0) {
                fn(object->curve, &here, 0, 0, 0, 0, &object->orbitAngle);
            }
        } else if (object->orbitsPoint != 0) {
            ComputeOnOffCameraHeading(self, &place);
        }
        BlendOnOffCameraPoint(block, &place, &blended, object);
    }
    // Keep the camera where it is: its angle, distance and height around the look point, pulled in
    // by the near distance.
    Vu0::Q(sum) = Vu0::Add(Vu0::Q(blended), Vu0::Q(g_camera->lookOffset));
    ConvertOffsetToCylindrical((const Vec4*)cam->position, &sum, &view->angle, &view->distance, &view->height);
    f32 reach = Fpu::Sqrt(view->distance * view->distance + view->height * view->height);
    f32 scale = (reach - cam->nearDistance) / reach;
    f32 lateral = view->distance * scale;
    f32 radial = view->height * scale;
    view->height = radial;
    view->distance = lateral;
    ComputePolarOffset((Vec3*)&polar, view->angle, lateral, radial);
    Vu0::Q(view->placedPosition) = Vu0::Add(Vu0::Q(sum), Vu0::Q(polar));
    // Reset the timers and take the object's zoom over.
    view->mode = 0;
    if (object != 0 && object->snapsCamera != 0) {
        RequestCameraSnap(cam, 0);
    }
    view->lastMoveTime = g_gameClock.time;
    view->holdStartTime = g_gameClock.time;
    view->lastTurnTime = g_gameClock.time - 10.0f;
    view->userTurned = 0;
    if (object != 0) {
        f32 fov = object->zoomOverride;
        if (fov != 0.0f) {
            object->savedZoom = g_camera->zoomGoal;
            g_camera->zoomGoal = fov;
        }
    }
    SetCameraAimOffsetFromScreenPoint(cam, &sum, ((OnOffCameraBlock*)block)->screenOffsetX, ((OnOffCameraBlock*)block)->screenOffsetY);
}

// Restores the camera's zoom goal from the source it overrode (if it did) and forgets the source.
void DeactivateOnOffCameraController(OnOffCameraController* self)
{
    OnOffObject* s = (OnOffObject*)self->ptr;
    if (s != 0) {
        if (s->zoomOverride != 0.0f) {
            Camera* g = g_camera;
            g->zoomGoal = s->savedZoom;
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

// Updates the object's rail angle for the target's point: for a curve it asks the curve (probably for
// the nearest parameter to the point), for a circle it takes the angle of the point around the
// centre scaled by the radius.
void ComputeOnOffCameraHeading(OnOffCameraController* self, CameraPlacement* placement)
{
    Vec4 blended;
    Vec4 here;
    Vec4 delta;
    OnOffObject* object = (OnOffObject*)self->ptr;
    if (!object)
        return;
    if (!object->curve && !object->orbitsPoint)
        return;
    BlendOnOffCameraPoint(GetOnOffObjectBlock(object), placement, &blended, 0);
    TransformPointBetweenFrames(0, object, &blended, &here);
    if (object->curve) {
        void (*fn)(PathCurve*, f32, Vec4*, VectorConstraint*, Vec4*, Vec4*, f32*, f32*) = object->curve->vt->findNearestNearLength;
        if (!fn)
            return;
        fn(object->curve, object->orbitAngle, &here, 0, 0, 0, 0, &object->orbitAngle);
    } else {
        Vu0::Q(delta) = Vu0::Sub(Vu0::Q(here), Vu0::Q(object->orbitCentre));
        f32 angle = ArctangentOfRatio(delta.y, delta.x);
        if (angle < 0.0f)
            angle += 6.2831855f;
        object->orbitAngle = angle * object->orbitRadius;
    }
}

// Per-frame update of the camera controller of an on/off object (looks like a camera rail, a
// curve or circle whose angle the camera follows): blends the target's point, lets the stick turn the
// camera (a button snaps it to the goal angle), otherwise drifts the angle toward what the rail
// wants and places the camera. Modes 1 and 2 are the rail's two sides, 4 is free turning.
void UpdateOnOffCameraController(OnOffCameraController* self, CameraPlacement* placement, PadRecord* pad, f32 dt)
{
    OnOffCameraView* view = (OnOffCameraView*)self;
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
    s32 flags;
    s32 hold;
    s32 limit;
    // What the object allows: the rail's two sides and free turning (orbitFlags 1, 2 and 4), the
    // hold and the limit drifts; without an object, free turning only.
    if (object != 0) {
        flags = object->orbitFlags;
        hold = object->holdEnabled;
        limit = object->limitEnabled;
    } else {
        limit = 0;
        flags = 4;
        hold = 0;
    }
    // The rail angle and the point the camera looks at, sprung toward the player's look point while
    // it asks for that (cameraSpringMode 2).
    ComputeOnOffCameraHeading(self, placement);
    OnOffCameraParams* block = (OnOffCameraParams*)GetOnOffObjectBlock(object);
    Vec4 blended;
    Vec4 sum;
    BlendOnOffCameraPoint(block, placement, &blended, object);
    if (target == g_player && target->cameraSpringMode == 2) {
        Vec4 goal;
        Vu0::Q(goal) = Vu0::Sub(Vu0::Q(target->cameraLookPoint), Vu0::Q(blended));
        SpringCameraVector(g_camera, &g_camera->lookOffset, &g_camera->lookVelocity, &goal, 8.0f, -6.0f, dt);
    }
    Vu0::Q(sum) = Vu0::Add(Vu0::Q(blended), Vu0::Q(g_camera->lookOffset));
    // The free turn fades out while the placement's flag 1 is set.
    view->turnScale = ApproachValueWithRamp(view->turnScale, (placement->pose.flags & 1) ? 0.0f : block->turnRate, dt, &g_onOffCameraFadeRamp, 0);
    view->holdStartTime = placement->pose.stampTime >? view->holdStartTime;
    Vec4 frame;
    Vec4 dir;
    Vec4 orbit1;
    Vec4 orbit2;
    f32 angle1, dist1, height1;
    f32 angle2, dist2, height2;
    // The camera places of the rail's two sides, as angle, distance and height around the look
    // point.
    if (object != 0 && (flags & 3)) {
        PlaceOnOffCameraFrame(object, &blended, &frame, &dir);
        if (object->usesCylindricalFrame != 0) {
            ConvertOffsetToCylindrical(&frame, (Vec4*)&g_zeroVector, &frame.x, &frame.y, &frame.z);
            if (view->active24 == 0) {
                frame.x += ClampToMagnitude(WrapAngle(view->frameAngle - frame.x), *(f32*)&object->frameAngleStepLimit);
            }
            view->frameAngle = frame.x;
        }
        if (flags & 1) {
            PlaceOnOffCameraOrbit(object->orbitAngle, *(f32*)&object->cameraBlock, object, &frame.x,
                                  object->cameraBlock.orbitPoly, object->cameraBlock.orbitRange, 1, &orbit1);
            ConvertOffsetToCylindrical(&orbit1, &sum, &angle1, &dist1, &height1);
        }
        if (object->orbitFlags & 2) {
            PlaceOnOffCameraOrbit(object->orbitAngle, *(f32*)&object->cameraBlock, object, &frame.x,
                                  object->cameraBlock.orbitPoly, object->cameraBlock.orbitRange, 2, &orbit2);
            ConvertOffsetToCylindrical(&orbit2, &sum, &angle2, &dist2, &height2);
        }
    }
    // A snap picks the mode: a given angle or the target's heading turns freely; otherwise the side
    // whose angle is nearer the target's heading.
    if (view->active24 != 0) {
        view->mode = 4;
    }
    if (cam->snapping != 0) {
        if (cam->hasSnapValue != 0) {
            view->mode = 4;
            view->angle = cam->snapValue;
        } else if (!(flags & 3)) {
            view->mode = 4;
            view->angle = placement->pose.heading;
        } else if (!(flags & 2)) {
            view->mode = 1;
        } else if (flags & 1) {
            f32 a = WrapAngle(angle1 - placement->pose.heading);
            f32 b = WrapAngle(angle2 - placement->pose.heading);
            if (__builtin_fabsf(a) < __builtin_fabsf(b)) {
                view->mode = 1;
            } else {
                view->mode = 2;
            }
        } else {
            view->mode = 2;
        }
        view->holdStartTime = g_gameClock.time;
        view->lastTurnTime = g_gameClock.time - 10.0f;
    }
    // A side the object does not allow falls back to free turning.
    if ((view->mode & flags) == 0 && 0 < view->mode && view->mode < 3) {
        view->mode = 4;
    }
    Vec4 offset;
    // The offset that leads the turn: toward the look-at object, scaled by a curve of its distance,
    // or the placement's direction.
    if (object != 0 && object->lookAtObject != 0) {
        Vec4 d;
        Vu0::Q(d) = Vu0::Sub(Vu0::Q((object->lookAtObject)->worldPos), Vu0::Q(placement->pose.position));
        d.z = 0.0f;
        const u128& zero = Vu0::Q(g_zeroVector);
        Vu0::Vec v = Vu0::Vec::Of(d);
        Vu0::Vec l = Vu0::Length(v);
        if (Vu0::ToFloat(l) < 0.0001f) {
            Vu0::Set(d, zero);
        } else {
            Vu0::Set(d, Vu0::DivX(v, l).q);
        }
        f32 x = Vu0::ToFloatMoved(l);
        f32* poly = (f32*)&object->lookOffsetCurve;
        f32 p = poly[0] + x * (poly[1] + x * poly[2]);
        f32 s = ((ValueRange*)&object->lookOffsetRange)->Clamp(p);
        Vu0::Set(offset, Vu0::MulX(Vu0::Vec::Of(d).q, Vu0::Scalar(s)));
    } else {
        offset = placement->pose.dir;
    }
    f32 angle = view->angle;
    // The second stick: its button (0x400) turns the camera to the target's heading; moving it
    // turns the camera by hand (or carries on a turn to that heading).
    if (pad->flags & 0x400) {
        if (flags & 4) {
            ClearPadPressedBits(pad, 0x400);
            StartSoundEffect(3, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            view->turningToGoal = 1;
            view->goalAngle = WrapAngle(placement->pose.heading);
            view->lastTurnTime = g_gameClock.time;
            view->userTurned = 1;
            goto done;
        }
    } else if (flags & 4) {
        if (0.0f < pad->secondStickMagnitude || view->angleVelocity != 0.0f || view->turningToGoal != 0) {
            if (view->mode != 4) {
                StartSoundEffect(3, 0, 0, 0, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f, 0, 0);
            }
            if (0.0f < pad->secondStickMagnitude) {
                view->turningToGoal = 0;
            }
            if (view->turningToGoal != 0) {
                angle = ApproachAngleClampingVelocity(view->angle, view->angleVelocity, view->goalAngle, step, &g_onOffCameraAngleRamp, &view->angleVelocity);
                if (angle == view->goalAngle) {
                    view->turningToGoal = 0;
                }
            } else {
                f32 x = pad->secondStickX;
                f32 lim = g_onOffCameraStepRate[0] * step;
                f32 v = view->angleVelocity;
                f32 lo = v - lim;
                f32 hi = v + lim;
                f32 want = x * __builtin_fabsf(x) * g_onOffCameraAimGain;
                f32 nv = (want < lo) ? lo : ((hi < want) ? hi : want);
                view->angleVelocity = nv;
                angle = WrapAngle(view->angle + nv * step);
            }
            view->mode = 4;
            view->lastTurnTime = g_gameClock.time;
            view->userTurned = 1;
            goto done;
        }
    }
    // Free turning: the camera swings round with the lead offset's sideways part (about the
    // object's or the placement's turn axis), less as the stick tilts and just after a turn by
    // hand.
    if (view->mode == 4) {
        Vec4 stick;
        Vu0::Vec n;
        n.q = Vu0::FromFloats(pad->stickX, pad->stickY, 0.0f);
        *(Vu0::Vec*)&stick = n;
        *(Vu0::Vec*)&stick = Vu0::NormalizeOr(Vu0::Vec::Of(stick), Vu0::Vec::Of(g_unitXVector));
        Vec4 toCam;
        Vu0::Q(toCam) = Vu0::Sub(Vu0::Q(sum), Vu0::Q(cam->position));
        toCam.z = 0.0f;
        const u128& unitX = Vu0::Q(g_unitXVector);
        Vu0::Vec v = Vu0::Vec::Of(toCam);
        Vu0::Vec l = Vu0::Length(v);
        if (Vu0::ToFloat(l) < 0.0001f) {
            Vu0::Set(toCam, unitX);
        } else {
            Vu0::Set(toCam, Vu0::DivX(v, l).q);
        }
        f32 dist = Vu0::ToFloat(l);
        s32 sel;
        if (object == 0 || (sel = object->axisMode) == -1) {
            sel = placement->pose.turnAxis;
        }
        Vec4 axis;
        switch (sel) {
        case 0:
            Vu0::Q(axis) = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(toCam));
            break;
        case 1:
            axis = toCam;
            break;
        }
        f32 turn = ClampToMagnitude(Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(axis))) / dist, g_onOffCameraTurnLimit) * view->turnScale;
        f32 y = stick.y;
        turn *= ((ValueRange*)g_onOffCameraTurnTiltLimits)->Clamp(g_onOffCameraTurnTiltCoefficients[0] + y * (g_onOffCameraTurnTiltCoefficients[1] + y * g_onOffCameraTurnTiltCoefficients[2]));
        f32 t = g_gameClock.time - view->lastTurnTime;
        turn *= g_unitRange.Limit(g_onOffCameraTurnBlendCoefficients[0] + t * (g_onOffCameraTurnBlendCoefficients[1] + t * g_onOffCameraTurnBlendCoefficients[2]));
        f32 next = WrapAngle(angle + turn * dt);
        if (!(flags & 3)) {
            angle = next;
            goto done;
        }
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
        } else if (view->mode == 1) {
            weight = 1.0f;
            goal = angle1;
        } else if (view->mode == 2) {
            weight = 1.0f;
            goal = angle2;
        } else {
            Vec4 fwd;
            Mat3 basis;
            if (target == g_player && target->state == 13) {
                fwd = target->velocity;
            } else {
                fwd = target->worldRot.r[0];
            }
            fwd.z = 0.0f;
            Vu0::Set(fwd, Vu0::NormalizeOr(Vu0::Vec::Of(fwd).q, Vu0::Q(g_unitXVector)));
            TransformDirectionBetweenFrames(object, 0, &dir, &dir);
            f32 d = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(fwd).q, Vu0::Vec::Of(dir).q));
            weight = d * d * (3.0f - __builtin_fabsf(d));
            if (!(flags & 2)) {
                goal = angle1;
            } else if (0.0f < d) {
                goal = angle1;
            } else {
                goal = angle2;
            }
        }
        // How fast it drifts: with the lead offset's length (faster while sneaking), times the
        // block's follow speed; the limit and hold drifts give a least speed once their delays ramp
        // in.
        f32 speed;
        if (g_player != 0) {
            if (g_player->state == PLAYER_STATE_CONTEXT && g_player->contextMode == PLAYER_CONTEXT_MODE_SNEAK) {
                f32 one = 1.0f;
                speed = one <? Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(offset), Vu0::Q(offset)))) * 0.005f;
            } else {
                f32 one = 1.0f;
                speed = one <? Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(Vu0::Q(offset), Vu0::Q(offset)))) * 0.0016666667f;
            }
        } else {
            speed = 0.0f;
        }
        speed *= block->followSpeed;
        if (limit != 0) {
            f32 sinceHold = g_gameClock.time - (view->holdStartTime + 0.75f);
            f32 sinceTurn = g_gameClock.time - (view->lastTurnTime + 10.0f);
            f32 ramp = object->limitRampTime;
            f32 s = 0.0f;
            if (0.0f < ramp) {
                s = ClampToRange(&g_unitRange, sinceHold / ramp);
                s *= ClampToRange(&g_unitRange, sinceTurn / object->limitRampTime);
            } else if (0.0f < sinceHold && 0.0f < sinceTurn) {
                s = 1.0f;
            }
            s *= object->limitSpeed;
            if (speed * weight < s) {
                weight = 1.0f;
                speed = s;
            }
        }
        if (hold != 0 && view->userTurned == 0) {
            f32 s;
            if (0.0f < object->holdRampTime) {
                s = ClampToRange(&g_unitRange, (g_gameClock.time - object->stateChangeTime) / object->holdRampTime);
            } else {
                s = 1.0f;
            }
            f32 hs = s * object->holdSpeed;
            if (speed * weight < hs) {
                weight = 1.0f;
                speed = hs;
            }
        }
        // Drift toward the goal angle within a ramped speed, blended with the free turn by weight;
        // crossing a side's angle within a quarter turn settles on that side.
        RampProfile prof;
        prof.maxSpeed = g_onOffCameraAngleProfileScales[0] * speed;
        prof.endSpeed = g_onOffCameraAngleProfileScales[1] * speed;
        prof.rampTime = g_onOffCameraAngleProfileScales[2];
        f32 a = ApproachAngleWithRamp(angle, WrapAngle(angle + WrapAngle(goal - angle)), dt, &prof, 0);
        f32 da = __builtin_fabsf(WrapAngle(goal - a));
        if (__builtin_fabsf(WrapAngle(goal - next)) < da) {
            a = next;
        }
        f32 e1 = WrapAngle(next - angle);
        f32 e2 = WrapAngle(a - angle);
        angle = WrapAngle(angle + (1.0f - weight) * e1 + weight * e2);
        if (view->active24 == 0) {
            if ((flags & 1) &&
                (WrapAngle(view->angle - view->lastAngle1) * WrapAngle(angle - angle1) <= 0.0f ||
                 __builtin_fabsf(WrapAngle(angle - angle1)) < 0.0001f) &&
                __builtin_fabsf(WrapAngle(angle - angle1)) < 1.5707964f) {
                view->mode = 1;
                view->userTurned = 1;
            } else if ((flags & 2) &&
                       (WrapAngle(view->angle - view->lastAngle2) * WrapAngle(angle - angle2) <= 0.0f ||
                        __builtin_fabsf(WrapAngle(angle - angle2)) < 0.0001f) &&
                       __builtin_fabsf(WrapAngle(angle - angle2)) < 1.5707964f) {
                view->mode = 2;
                view->userTurned = 1;
            }
        }
    }
done:
    f32 placeAngle, placeDist, placeHeight;
    f32 roll;
    f32 pitch;
    // Where to place the camera: at a side's place, or when turning freely at the block's place
    // (without a rail) or a smooth blend of the two sides' places by angle.
    switch (view->mode) {
    case 1:
        placeAngle = angle1;
        placeDist = dist1;
        placeHeight = height1;
        roll = block->screenOffsetX;
        pitch = block->screenOffsetY;
        break;
    case 2:
        placeAngle = angle2;
        placeDist = dist2;
        placeHeight = height2;
        roll = -block->screenOffsetX;
        pitch = block->screenOffsetY;
        break;
    case 4:
        placeAngle = angle;
        if (!(flags & 3)) {
            placeDist = __builtin_fabsf(block->distance);
            placeHeight = block->height;
            roll = block->screenOffsetX;
            pitch = block->screenOffsetY;
        } else {
            f32 blend;
            if (!(flags & 2)) {
                blend = 1.0f;
            } else if ((flags & 1) == 0) {
                blend = 0.0f;
            } else {
                if (angle1 > view->angle && angle2 > view->angle) {
                    if (angle2 < angle1) {
                        angle1 -= 6.2831855f;
                    } else {
                        angle2 -= 6.2831855f;
                    }
                } else if (angle1 < view->angle && angle2 < view->angle) {
                    if (angle1 < angle2) {
                        angle1 += 6.2831855f;
                    } else {
                        angle2 += 6.2831855f;
                    }
                }
                blend = (view->angle - angle2) / (angle1 - angle2);
                blend = blend * blend * (3.0f - (blend + blend));
            }
            f32 otherBlend = 1.0f - blend;
            f32 r = block->screenOffsetX;
            placeDist = blend * dist1 + otherBlend * dist2;
            placeHeight = blend * height1 + otherBlend * height2;
            roll = blend * r + otherBlend * -r;
            pitch = block->screenOffsetY;
        }
        break;
    }
    // Spring the distance and height toward the place, unless snapping.
    if (cam->snapping == 0) {
        view->distanceVelocity = (block->springDamping * g_cameraAimSpringDamping * dt + 1.0f) * view->distanceVelocity + (placeDist - view->distance) * block->springStiffness * g_cameraAimSpringStiffness * dt;
        placeDist = view->distance + view->distanceVelocity * dt;
        view->heightVelocity = (block->springDamping * g_cameraAimSpringDamping * dt + 1.0f) * view->heightVelocity + (placeHeight - view->height) * block->springStiffness * g_cameraAimSpringStiffness * dt;
        placeHeight = view->height + view->heightVelocity * dt;
    } else {
        view->distanceVelocity = view->heightVelocity = 0.0f;
    }
    Vec4 polar;
    ComputePolarOffset((Vec3*)&polar, placeAngle, placeDist, placeHeight);
    Vec4 pos;
    Vu0::Set(pos, Vu0::Add(Vu0::Q(sum), Vu0::Q(polar)));
    // Keep the camera out of the geometry: on a snap find a free angle, otherwise push it out.
    if (object == 0 || object->skipsGeometryPush == 0) {
        if (cam->snapping != 0) {
            if (cam->hasSnapValue == 0) {
                FindFreeOnOffCameraAngle(self, &sum, &pos, &pos);
            }
        } else if (g_onOffCameraPushDisabled == 0) {
            PushCameraOutOfGeometry(cam, (Quad16*)&view->placedPosition, (Quad16*)&pos, &pos);
        }
    }
    // Keep the place, aim the camera from beyond the near distance, fade the parts in the way and
    // check the target stays in sight.
    ConvertOffsetToCylindrical(&pos, &sum, &placeAngle, &placeDist, &placeHeight);
    view->placedPosition = pos;
    ComputePolarOffset((Vec3*)&polar, placeAngle, placeDist, placeHeight);
    u128 len = Vu0::Length(Vu0::Q(polar));
    f32 l = Vu0::ToFloatMoved(len);
    Vu0::Q(pos) = Vu0::Add(Vu0::Q(sum), Vu0::MulX(Vu0::Q(polar), Vu0::Scalar((l + cam->nearDistance) / l)));
    AimCameraAtPointWithSpring(cam, &sum, &pos, roll, pitch);
    view->angle = placeAngle;
    view->distance = placeDist;
    view->height = placeHeight;
    view->lastAngle1 = angle1;
    view->lastAngle2 = angle2;
    FadeCameraObstructingParts(cam);
    view->active24 = 0;
    FindFreeOnOffCameraScreenSpan(self, &sum);
}

// Checks whether the camera can see five probe points around the target; when it cannot for
// longer than a delay it queues a camera snap. Skipped while the pad select flag is held, a flag
// is set or the last move is recent.
void FindFreeOnOffCameraScreenSpan(CameraController* self, Vec4* center)
{
    Vec4 lo;
    Vec4 hi;
    Vec4 nearPoint;
    Vec4 pts[5];
    Mat3 basis;
    s32 count;
    Collider** list;
    f32 spanEnd;
    s32 i;
    Camera* cam = (Camera*)self->owner;
    Collider* target = (Collider*)cam->stack[0].target;
    if (g_padSelectFlags & 2) {
        ((OnOffCameraController*)self)->lastMoveTime = g_gameTime;
        return;
    }
    if (self->ptr != 0 && ((OnOffObject*)self->ptr)->skipsGeometryPush != 0) {
        return;
    }
    if (g_onOffCameraPushDisabled != 0) {
        return;
    }
    if (g_gameClock.time - ((OnOffCameraController*)self)->lastMoveTime < g_onOffCameraMoveCooldown) {
        return;
    }
    // Five probe points around the target in a frame facing the camera, and the box around them and
    // the camera.
    lo = hi = *(Vec4*)cam->position;
    *(Vu0::Vec*)&basis.r[2] = Vu0::Vec::Of(g_unitZVector);
    Vu0::Vec side = Vu0::NormalizeOr(Vu0::Cross(Vu0::Vec::Of(g_unitZVector), Vu0::Sub(Vu0::Vec::Of(target->worldPos), Vu0::Vec::Of(cam->position))), Vu0::Vec::Of(g_unitXVector));
    *(Vu0::Vec*)&basis.r[1] = side;
    *(Vu0::Vec*)&basis.r[0] = Vu0::Cross(Vu0::Vec::Of(basis.r[2]), side);
    for (i = 0; (u32)i < 5; i++) {
        Vu0::Vec p = Vu0::Add(Vu0::Vec::Of(target->worldPos), Vu0::Rotate(basis, Vu0::Vec::Of(g_onOffCameraProbeOffsets[i])));
        *(Vu0::Vec*)&lo = Vu0::Min(Vu0::Vec::Of(lo), p);
        *(Vu0::Vec*)&hi = Vu0::Max(Vu0::Vec::Of(lo), p);
        *(Vu0::Vec*)&pts[i] = p;
    }
    PushBackMemoryMark();
    GatherCollidersInBox(g_currentWorld, 0, &lo, &hi, (s32 (*)(void*, Collider*))HasColliderSecondTree, 0, &count, &list);
    // In sight while any probe has a free line to the camera's near plane; out of sight too long,
    // the camera snaps.
    for (i = 0; (u32)i < 5; i++) {
        ProjectPointToCamera(cam, &pts[i], (f32*)&nearPoint);
        nearPoint.z = cam->nearDistance;
        UnprojectCameraPoint(cam, (f32*)&nearPoint, &nearPoint);
        if (FindFirstFreeSpan(count, list, &pts[i], &nearPoint, 0.0f, 0, &spanEnd) != 0 && 1.0f <= spanEnd) {
            ((OnOffCameraController*)self)->lastMoveTime = g_gameClock.time;
            break;
        }
    }
    PopBackMemoryMark();
    if (g_onOffCameraRetryDelay < g_gameClock.time - ((OnOffCameraController*)self)->lastMoveTime) {
        QueueCameraSnap(cam);
    }
}

// The weight of a push-out candidate: its own value (FindFreeOnOffCameraAngle's measure).
f32 GetSpanCandidateValue(void* context, void* ignoredA, void* ignoredB, SpanCandidate* candidate)
{
    return candidate->value;
}

// Looks for a camera position that sees the target through free space: from the point from and the
// wanted position it finds the first free span among the colliders in the box, and when that is
// blocked tries angles around the target (alternating sides, up to half a turn) to pick the one
// with the best score; the position is then pushed out of the geometry into *out.
void FindFreeOnOffCameraAngle(CameraController* self, Vec4* from, Vec4* wanted, Vec4* out)
{
    Vec4 lo;
    Vec4 hi;
    Vec4 pos;
    Vec4 best;
    s32 count;
    Collider** list;
    f32 spanLo;
    f32 spanHi;
    f32 m0;
    f32 m1;
    f32 m2;
    Camera* cam = (Camera*)self->owner;
    Collider* target = (Collider*)cam->stack[0].target;
    PushBackMemoryMark();
    Vu0::Q(lo) = Vu0::Min(Vu0::Q(*from), Vu0::Min(Vu0::Q(*wanted), Vu0::Q(target->worldPos)));
    Vu0::Q(hi) = Vu0::Max(Vu0::Q(*from), Vu0::Max(Vu0::Q(*wanted), Vu0::Q(target->worldPos)));
    GatherCollidersInBox(g_currentWorld, 0, &lo, &hi, (s32 (*)(void*, Collider*))HasColliderSecondTree, 0, &count, &list);
    // A free point near the target to look from, and how far the line to the wanted place stays
    // free.
    FindNearestFreePointAround(count, list, &target->worldPos, &pos, 500.0f);
    FindFirstFreeSpan(count, list, &pos, wanted, 0.0f, &spanLo, &spanHi);
    if (spanHi < 1.0f) {
        Vec4 dir;
        Vec4 cand;
        Vec4 mixed;
        ((OnOffCameraController*)self)->mode = 4;
        ConvertOffsetToCylindrical(wanted, from, &m0, &m1, &m2);
        f32 bestScore = 3.40282347e+38f;
        f32 angle = 0.0f;
        f32 next;
        // Blocked: try angles alternately either side, widening by about 16 degrees, each scored by
        // its blocked part and its angle; stop once no wider angle can score better.
        do {
            ComputePolarOffset((Vec3*)&dir, m0 + angle, m1, m2);
            Vu0::Q(cand) = Vu0::Add(Vu0::Q(*from), Vu0::Q(dir));
            FindFirstFreeSpan(count, list, &pos, &cand, 0.0f, &spanLo, &spanHi);
            f32 score = (1.25f - spanHi) * (__builtin_fabsf(angle) + 0.47123894f);
            if (score < bestScore) {
                bestScore = score;
                Vu0::Q(mixed) = Vu0::MulXSum(Vu0::Q(pos), Vu0::Scalar(1.0f - spanHi), Vu0::Q(cand), Vu0::Scalar(spanHi));
            }
            next = -angle;
            if (angle <= 0.0f) {
                next = next + 0.28559935f;
            }
            angle = next;
            if (bestScore < (__builtin_fabsf(next) + 0.47123894f) * 0.25f) {
                break;
            }
        } while (next < 3.1415927f);
        best = mixed;
    } else {
        Vu0::Q(best) = Vu0::MulXSum(Vu0::Q(pos), Vu0::Scalar(1.0f - spanHi), Vu0::Q(*wanted), Vu0::Scalar(spanHi));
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

// Sets a link's other link from its index in the table, -1 for none.
static inline void SetLink(MeshLink* link, s32 which, MeshLink* links, s32 k)
{
    if (k == -1) {
        link->next[which] = 0;
    } else {
        link->next[which] = &links[k];
    }
}

// Reads from a stream a table of n points (a float and a vector each) and a table of m links
// between them (a point and two link ids), allocated from front memory; gives the counts and
// tables through the four out pointers.
void ReadMeshTables(void* stream, void* nOut, void* pointsOut, void* mOut, void* linksOut)
{
    BufferedStream* s = (BufferedStream*)stream;
    s32 n = ReadBufferedU16(s);
    MeshPoint* points = (MeshPoint*)AllocateFrontMemory(n * sizeof(MeshPoint));
    for (s32 i = 0; i < n; i++) {
        points[i].f = ReadBufferedFloat(s);
        ReadBufferedVector3(s, &points[i].v);
    }
    s32 m = ReadBufferedU16(s);
    MeshLink* links = (MeshLink*)AllocateFrontMemory(m * sizeof(MeshLink));
    for (s32 i = 0; i < m; i++) {
        MeshLink* link = &links[i];
        link->point = &points[ReadBufferedU16(s)];
        SetLink(link, 0, links, ReadBufferedS16(s));
        SetLink(link, 1, links, ReadBufferedS16(s));
    }
    *(s32*)nOut = n;
    *(MeshPoint**)pointsOut = points;
    *(s32*)mOut = m;
    *(MeshLink**)linksOut = links;
}

ASM_FUNC(func_001E4DC0);

// The request starts empty: no key, no flags and no arrival point.
WorldLoadRequest::WorldLoadRequest()
{
    key = 0;
    flags = 0;
    arrivalKeyB = arrivalKeyA = -1;
    FillMemory(&current, 0, 0x20);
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

// Loads the world that was asked for (a key block), if any: opens its sector stream, resets and
// rebuilds the world from the stream (showing a load progress), saves to the memory card when the
// entry changed and the option is set, then resets the camera, sound and contacts for the new
// world and places the player. Always clears the request state at the end.
void RunPendingWorldLoad(WorldLoadRequest* self)
{
    KeyId key;
    WorldKeyBlock blob;
    LoadProgress o30;
    U32P w60, w70, w80, w90;
    OwnedStream sub;
    SetScreenOwner(2);
    if (self->key != 0) {
        ClearKeyId(&key);
        blob = *self->key;
        self->key = 0;
        // The world's sectors, each word kept XORed with another word of the block; no sectors, no
        // load.
        key.second = blob.w[1] ^ blob.w[7];
        key.first = blob.w[0] ^ blob.w[5];
        if (key.second == 0) goto end;
        {
            WorldKeyBlock* currentKey = &self->current;
            // Read the new world under a load progress display: reset the old one, enter the level
            // and load the world record.
            s32 ne = !SameWorldKey::Of(&blob, currentKey);
            w60.v = 0x3F00;
            w70.v = 0x3F3F3F;
            w80.v = 0x3F3F;
            w90.v = 0x3F;
            InitLoadProgress(&o30, &w60, &w70, &w80, &w90);
            InitBufferedStream(&sub, 0x340C00, g_packetBufferMemory, 6);
            sub.SetOwner(&o30);
            if (sub.owner != 0) BeginLoadProgress((LoadProgress*)sub.owner);
            if (OpenBufferedSectorStreamRange(&sub, &key) == 0) {
                DestroyBufferedStream(&sub, 2);
                goto end;
            }
            ResetWorldSubsystems(g_currentWorld);
            g_currentWorld = 0;
            ReadBufferedBlockHeader(ne, &sub);
            SetGameClockTime(&g_gameClock, 0.0f);
            SetPadSelectFlags(0x80);
            self->current = blob;
            EnterLevel((LevelInfo*)currentKey, self->flags);
            g_currentWorld = (World*)CreateTypedRecord(0x6C, 0, 0, 3, -1);
            SetVolumeChannelFactor(0xA, 0, 0.0f);
            g_currentWorld->desc->load(g_currentWorld, &sub);
            CloseBufferedStream(&sub);
            if (sub.owner != 0) EndLoadProgress((LoadProgress*)sub.owner);
            // After a change of level, save automatically when that option is on.
            if (g_saveData->optionFlags & 0x100) {
                GameProgress* c = g_memoryCard.image;
                if (c != 0 && (c->episodeIndex != g_saveData->episodeIndex || c->levelIndex != g_saveData->levelIndex))
                    StartMemoryCardSave(&g_memoryCard);
            }
            DestroyBufferedStream(&sub, 2);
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
    ClearScreenOwner(2);
    self->state = 0;
}

// Reloads the level loaded last, at its default arrival point, after muting IOP volume channel 8.
// The mode picks what EnterLevel does on arrival: 0 keeps lives and charms, 2 resets
// them, 3 resets the whole session. Mode 1 restarts from the last checkpoint instead
// (StartScreenFadeFromFlagTable).
void ReloadLevel(s32 mode)
{
    s32 n;
    SetIopVolumeChannel8(0.0f);
    switch (mode) {
    case 0:
        n = 0;
        break;
    case 1:
        StartScreenFadeFromFlagTable(&g_flagTable);
        return;
    case 2:
        n = 2;
        break;
    case 3:
        n = 4;
        break;
    }
    QueueWorldLoad(&g_worldLoadRequest, &g_worldLoadRequest.current, -1, -1, n);
}
