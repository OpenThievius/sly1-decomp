// SPDX-License-Identifier: CC0-1.0
#include "common.h"
#include "asm_functions.h"
#include "asm_func.h"
#include "switched_collider.h"
#include "fpu.h"
#include "vu0.h"
#include "globals.h"
#include "object_link.h"
#include "attachment.h"
#include "pad_record.h"
#include "game_clock.h"
#include "ramp_profile.h"
#include "vu0.h"
#include "mesh_collision.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/collider_span.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/sound_system.h"
#include "functions/switched_collider.h"
#include "functions/turning_collider.h"
#include "functions/warp_menu.h"
#include "functions/world_contacts.h"

extern s32 g_lastPhaseSoundId;

extern "C" f32 ArctangentOfRatio(f32 y, f32 x);

// The largest float (FLT_MAX), the start of a search for the least.
#define TURNING_FLOAT_MAX 3.40282347e+38f
// The time a probe span keeps while it has found nothing: later than any hit.
#define PART_PROBE_NO_HIT TURNING_FLOAT_MAX
// The gap left between a part probe's end and the link's anchor object.
#define PART_PROBE_ANCHOR_GAP 15.0f
// The least up component (z) of a contact normal that IsTurningColliderGroundContact takes as ground.
#define TURNING_GROUND_MIN_UP 0.7f
// The contact kind CollectTurningColliderContacts adds for a steep side contact: the normal
// flattened to horizontal (no contact builder in collider_contact.cpp makes it).
#define TURNING_CONTACT_KIND_SIDE 10
// The least gravity scale SetTurningColliderGravityScale accepts.
#define TURNING_MIN_GRAVITY_SCALE 0.1f
// The LinkRecord::linkFlags bit SetTurningColliderLinkFlag toggles: link_constraint.cpp's
// LINK_CHAIN_LIMIT_REACH (pull the chain's end in when its target is out of reach).
#define TURNING_LINK_LIMIT_REACH 0x2
// CollectColliderSpansInTree's spanKind: the segment enters or leaves the surface.
#define PROBE_SPAN_ENTER 0
#define PROBE_SPAN_LEAVE 1
// The four step sounds PlayPhaseCrossingSound picks from.
#define STEP_SOUND_FIRST 0x47
#define STEP_SOUND_LAST 0x4A
#define STEP_SOUND_COUNT (STEP_SOUND_LAST - STEP_SOUND_FIRST + 1)

// The file's .data, in retail's order.
f32 g_contactSideSigns[2] = { 1.0f, -1.0f };
ObjectLink g_turningColliderLinks[6] = { {6, 0x36, 0x61C}, {6, 0x35, 0x618}, {6, 0x37, 0x628}, {6, 0x3A, 0x62C}, {6, 0x38, 0x620}, {6, 0x3B, 0x624} };
f32 g_turningColliderPushFactor = 0.5f;
Vec4 g_turningColliderHeadingWeightCurve = { 1.0f, -1.0f, 0.0f, 0.0f };
s32 g_turningColliderRestRamp[3] = { 0x453B8000, 0, 0x40000000 };
s32 g_turningColliderSinkRamp[3] = { 0x453B8000, 0, 0x3E800000 };
f32 g_previousStickLevel = 0;
f32 g_phaseSoundMinInterval[1] = { 0.1f };
f32 g_phaseTimeOffset = -0.033f;
f32 g_turningColliderHookRamp[3] = { 300.0f, 0.0f, 0.25f };
f32 g_turningColliderContactFriction = 1.5f;
f32 D_00274B78 = 2.0f;
f32 D_00274B7C = 0.0333333351f;
f32 g_turningColliderTurnRampDefaults[3] = { 25.0f, 0.0f, 0.25f };

// Three words copied whole from .data to a place only 4-aligned: the first two as one
// unaligned doubleword.
struct __attribute__((packed)) UnalignedPair { u64 v; };
struct ThreeWords { UnalignedPair a; s32 b; };

// Initialises the switched collider with a gravity scale of 1.0, its push factor, the ramp
// scaled by 1.0 and its heading curve and rest and sink ramps taken from constants.
void InitTurningCollider(TurningCollider* self)
{
    InitSwitchedCollider(self);
    self->gravityScale = 1.0f;
    self->pushFactor = g_turningColliderPushFactor;
    ScaleTurningColliderRamp(self, 1.0f);
    self->headingWeightCurve = g_turningColliderHeadingWeightCurve;
    *(ThreeWords*)self->restRamp = *(ThreeWords*)g_turningColliderRestRamp;
    *(ThreeWords*)self->sinkRamp = *(ThreeWords*)g_turningColliderSinkRamp;
}

// Starts the placed object, resolves its six links and sets their link flag, picks its two link
// parts: each foot tip when it is set, otherwise the leg part, and sets the heading matrix to
// identity.
void StartTurningCollider(TurningCollider* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, 6, g_turningColliderLinks);
    SetTurningColliderLinkFlag(self, 1);
    if (self->footTipA != 0) {
        self->linkPartA = self->footTipA;
    } else {
        self->linkPartA = self->legPartA;
    }
    if (self->footTipB != 0) {
        self->linkPartB = self->footTipB;
    } else {
        self->linkPartB = self->legPartB;
    }
    // Copied through a pointer: assigned directly, the matrix's address is formed after the copy
    Mat3* dst = &self->headingMatrix;
    *dst = g_identityMatrix;
}

// Sets or clears the limit-reach bit in the link records of the two arm parts (armPartB, then
// armPartA) whose records pose a two-segment chain. Clearing through armPartA clears armPartB's
// record instead, as retail does.
void SetTurningColliderLinkFlag(TurningCollider* self, s32 set)
{
    PlacedObject* armB = self->armPartB;
    if (armB != 0) {
        LinkRecord* record = armB->linkRecord;
        if (record != 0 && (record->flags & LINK_TWO_SEGMENT_CHAIN) != 0) {
            if (set != 0) record->linkFlags |= TURNING_LINK_LIMIT_REACH;
            else record->linkFlags &= ~TURNING_LINK_LIMIT_REACH;
        }
    }
    PlacedObject* armA = self->armPartA;
    if (armA != 0) {
        LinkRecord* record = armA->linkRecord;
        if (record != 0 && (record->flags & LINK_TWO_SEGMENT_CHAIN) != 0) {
            if (set != 0) record->linkFlags |= TURNING_LINK_LIMIT_REACH;
            else self->armPartB->linkRecord->linkFlags &= ~TURNING_LINK_LIMIT_REACH;
        }
    }
}

// Builds a probe segment for the part: if the object's link record poses a two-segment chain, the
// probe runs from a point radius below the part's position, back along the direction from the link
// record's anchor object toward the link's point, for that distance minus 15. Leaves valid at 0
// when there is no link or the distance is under 0.0001.
// The floats stand among the other parameters where retail's callers evaluate them: the EE passes
// them in their own registers, so only a caller's code shows their place.
void BuildPartProbeTowardLink(void* unused0, PlacedObject* part, void* unused2, PlacedObject* obj, f32 radius, FootProbe* out)
{
    Vec4 linkPoint;
    Vec4 dir;
    out->valid = 0;
    LinkRecord* record = obj->linkRecord;
    if (record != 0 && (record->flags & LINK_TWO_SEGMENT_CHAIN) != 0) {
        // The direction from the link's anchor object to the link's point
        TransformPointBetweenFrames(obj, 0, (Vec4*)&record->quads[0], &linkPoint);
        Vu0::Q(dir) = Vu0::Sub(Vu0::Q(linkPoint), Vu0::Q(((PlacedObject*)obj->linkRecord->linkParent)->worldPos));
        u128 len = Vu0::Length(Vu0::Q(dir));
        const Vec4* fallback = &g_unitXVector;
        if (Vu0::ToFloat(len) < 0.0001f) {
            dir = *fallback;
        } else {
            Vu0::Q(dir) = Vu0::DivX(Vu0::Q(dir), len);
        }
        f32 dist = Vu0::ToFloatMoved(len) - PART_PROBE_ANCHOR_GAP;
        out->distance = dist;
        if (dist < 0.0001f) {
            return;
        }
        // The probe runs from radius below the part, back along that direction
        u128 base = Vu0::MulAddX(Vu0::Q(part->worldPos), Vu0::Q(g_unitZVector), Vu0::Scalar(-radius));
        u128 tip = Vu0::MulAddX(base, Vu0::Q(dir), Vu0::Scalar(-dist));
        Vu0::Q(out->pointB) = tip;
        out->valid = 1;
        Vu0::Q(out->pointA) = base;
        out->span.time[0] = PART_PROBE_NO_HIT;
    }
}

// Collects up to 2 spans of the collider's tree node between the part's two points (skipping one
// that starts at time 0) and keeps the nearest one (smallest first time) in the part's span.
void KeepNearestPartSpan(void* unused, void* collider, void* node, FootProbe* probe)
{
    ColliderSpan spans[2];
    s32 count;
    s32 first;
    if (probe->valid == 0) return;
    count = CollectColliderSpansInTree((Collider*)collider, node, &probe->pointB, &probe->pointA, 2, spans);
    // A span starting at time 0 is the probe already touching at its start: skip it
    first = 0;
    if (count > 0) {
        if (spans[0].time[0] == 0.0f) first = 1;
    }
    if (first >= count) return;
    if (spans[first].time[0] < probe->span.time[0]) {
        probe->span = spans[first];
    }
}

// If the probe is valid, clears it and, when it recorded a hit, moves the part to the point the
// probe found (converted into the part's parent frame), then removes from its velocity the
// component going into the hit surface: when the part's motion relative to frameObject runs into
// the surface normal, the normal times that depth is added back.
void PlacePartAtProbeSpan(void* unused0, PlacedObject* frameObject, PlacedObject* part, FootProbe* probe)
{
    Vec4 dir;
    Vec4 pos;
    Vec4 vel;
    if (probe->valid != 0) {
        probe->valid = 0;
        if (probe->span.time[0] != PART_PROBE_NO_HIT) {
            // Move the part by the hit's offset from the probe's start, plus the probe's unit direction
            u128 distance = Vu0::FromFloatAt(probe->distance);
            Vu0::Set(vel, distance);
            Vu0::Q(dir) = Vu0::DivX(Vu0::Sub(Vu0::Q(probe->pointA), Vu0::Q(probe->pointB)), distance);
            Vu0::Q(pos) = Vu0::Add(Vu0::Add(Vu0::Q(part->worldPos), Vu0::Sub(Vu0::Q(probe->span.q[0]), Vu0::Q(probe->pointA))), Vu0::Q(dir));
            TransformPointBetweenFrames(0, (PlacedObject*)part->parent, &pos, &pos);
            part->desc02()->setPosition(part, &pos);
            // Cancel the motion into the surface (span.q[2] is its normal)
            ComputeObjectMotionInFrame(part, 0, &frameObject->worldPos, &vel, 0, 0, 0);
            f32 depth = Vu0::ToFloat(Vu0::Dot(Vu0::Q(vel), Vu0::Q(probe->span.q[2])));
            if (depth < 0.0f) {
                TransformDirectionBetweenFrames(0, (PlacedObject*)part->parent, (Vec4*)&probe->span.q[2], &dir);
                const PlacedObjectDescriptor* desc = part->desc02();
                Vu0::Q(vel) = Vu0::MulAddX(Vu0::Q(part->velocity), Vu0::Q(dir), Vu0::Scalar(-depth));
                desc->setVelocity(part, &vel);
            }
        }
    }
}

// Slot 37 (draw) of class 0x06: draws it as a plain collider.
void DrawTurningCollider(TurningCollider* self, void* unused1, void* unused2)
{
    DrawCollider(self, unused1, unused2);
}

// Takes the heading of the pad's stick relative to the camera when the stick is pushed harder
// than it was a moment ago (the remembered level falls by 0.25 per call), otherwise keeps the
// current heading; remembers the stick level.
void ReadTurningColliderStickHeading(TurningCollider* self, PadRecord* pad)
{
    g_previousStickLevel = (g_previousStickLevel - 0.25f >? 0.0f);
    if (g_previousStickLevel < pad->stickMagnitude) {
        ComputeCameraRelativeStickHeading(g_camera, pad, 0, &self->stickHeading);
    } else {
        self->stickHeading = self->heading;
    }
    f32 level = pad->stickMagnitude;
    self->stickLevel = level;
    g_previousStickLevel = level;
}

// Sets the player's step phase to phase and, when it crosses one of the two step points
// settings[0] and settings[1] (and g_phaseSoundMinInterval has passed since stepSoundHoldTime),
// plays a step sound at the player, never the same one twice in a row, with the volume
// settings[2] or settings[3], then varies the pitch. The second test reads stepPhase back from
// the player, as retail does. A point at offset is crossed when the phase now lies in the first
// half-cycle after it and lay in the second half before; the test is written out twice because
// as an inline helper the compiler keeps a flag instead of branching straight to the sound.
void PlayPhaseCrossingSound(Player* self, f32* settings, f32 phase)
{
    f32 oldPhase = self->stepPhase;
    f32 volume;
    self->stepPhase = phase;
    if (g_gameClock.time - self->stepSoundHoldTime < g_phaseSoundMinInterval[0]) return;
    if (WrapModulo(phase - settings[0], 1.0f) < 0.5f && 0.5f < WrapModulo(oldPhase - settings[0], 1.0f)) {
        volume = settings[2];
    } else if (WrapModulo(self->stepPhase - settings[1], 1.0f) < 0.5f && 0.5f < WrapModulo(oldPhase - settings[1], 1.0f)) {
        volume = settings[3];
    } else {
        return;
    }
    // A repeat of the last sound moves on to the next of the four
    s32 sound = RandomIntInRange(STEP_SOUND_FIRST, STEP_SOUND_LAST);
    if (sound == g_lastPhaseSoundId) {
        sound = (sound - STEP_SOUND_FIRST + 1) % STEP_SOUND_COUNT + STEP_SOUND_FIRST;
    }
    g_lastPhaseSoundId = sound;
    StartSoundEffect(sound, 0, 0, (Vec4*)&self->worldPos, 1000.0f, 200.0f, volume, 0.0f, 0.0f, 0, 0);
    PlaySoundWithWanderingPitch();
}

// Each vertex's velocity toward the other mesh's vertex in the world: the vertex moved by
// the ramp over this frame, as a speed. The count runs down (`--i >= 0`) and the floats are
// read by index, which loop.c reduces to the walking pointers of retail's inner loop; written
// as pointer copies (`f32* c = (f32*)cur`), CSE after loop makes the copies canonical and the
// increments PRE hoisted read them (docs/TOOLCHAIN.md).
void TrackFollowedMeshVertexVelocities(TurningCollider* self)
{
    Collider* other = (Collider*)self->followedMesh;
    if (other != 0) {
        Vec4* src = (Vec4*)other->mesh.verts;
        Vec4* cur = (Vec4*)self->mesh.verts;
        Vec4* dst = *(Vec4**)self->hook;
        for (s32 i = other->mesh.vertCount; --i >= 0; ) {
            Vec4 world;
            Vu0::Q(world) = Vu0::Add(Vu0::Q(other->pos), Vu0::Rotate(other->rot, Vu0::Q(*src)));
            for (s32 axis = 0; axis < 3; axis++) {
                f32 approached = ApproachValueWithRamp((&cur->x)[axis], (&world.x)[axis], g_gameClock.dt, (RampProfile*)g_turningColliderHookRamp, 0);
                (&dst->x)[axis] = (approached - (&cur->x)[axis]) / g_gameClock.dt;
            }
            src++;
            cur++;
            dst++;
        }
    }
}

// Starts following another collider's mesh (0 for none): copies the world position of each of its
// vertices over the collider's own and zeroes its speed, or, unless all is set, only of those
// within 1 of every face plane; when anything changed, clears the root's state bits 7 and steps the
// mesh motion once.
//
// The point is a Vu0::Vec value: its temporaries are stores in the plane loop when CSE runs,
// so cse_around_loop keeps the loop's own read of the face count, which GCSE and loop.c turn
// into retail's `move a3,v0`. `changed = 0` after the pointers keeps jump.c from hoisting
// `changed = 1` above the test of `other` (docs/TOOLCHAIN.md). The goto skips a vertex outside
// a plane: a break with a test of j after the loop, or an inline plane test, each add code.
void SetTurningColliderFollowedMesh(TurningCollider* self, Collider* other, s32 all)
{
    if (other == self->followedMesh) {
        return;
    }
    s32 changed;
    if (other == 0) {
        changed = 1;
    } else {
        // Copy each vertex's world position (within 1 of every face plane unless all), zeroing its
        // speed
        Vec4* vel = *(Vec4**)self->hook;
        Vec4* out = (Vec4*)self->mesh.verts;
        Vec4* in = (Vec4*)other->mesh.verts;
        changed = 0;
        for (s32 i = 0; i < other->mesh.vertCount; i++) {
            Vu0::Vec point = Vu0::Add(Vu0::Vec::Of(other->pos), Vu0::Rotate(other->rot, Vu0::Vec::Of(in[i])));
            if (all == 0) {
                for (s32 j = 0; j < other->mesh.faceCount; j++) {
                    MeshFace* face = &((MeshFace*)self->mesh.faces)[j];
                    if (Vu0::ToFloat(Vu0::Dot(point, Vu0::Vec::Of(face->normal))) - face->dist > 1.0f) {
                        goto nextVertex;
                    }
                }
            }
            changed = 1;
            Vu0::Q(out[i]) = point.q;
            vel[i] = g_zeroVector;
        nextVertex:;
        }
    }
    // A change wakes the root and steps the mesh motion
    if (changed) {
        ClearRootObjectStateBits(self->world, self, 7);
        if (self->hook != 0) {
            AdvanceColliderMeshMotion(self, 0.0f);
        }
    }
    self->followedMesh = other;
}

// Updates the switched collider and tracks the velocities of the mesh vertices it follows.
void UpdateTurningCollider(TurningCollider* self, f32 dt)
{
    UpdateSwitchedCollider(self, dt);
    TrackFollowedMeshVertexVelocities(self);
}

// Always 3.
s32 GetTurningColliderContactMode(void) { return 3; }

// Computes the collider's impulse response with its mode (angularAnchorMode) temporarily set to the one
// the class's method 55 gives.
void ComputeTurningColliderImpulseResponse(TurningCollider* self, s32 flags, BodyContact* contact, s32 end, ContactEnd* hit, ImpulseRow* rows)
{
    s32 old = self->angularAnchorMode;
    self->angularAnchorMode = self->desc06()->getContactMode(self);
    ComputeColliderImpulseResponse(self, flags, contact, end, hit, rows);
    self->angularAnchorMode = old;
}

// Sets the collider's rotation and takes the heading and stick heading from it.
void SetTurningColliderRotation(TurningCollider* self, Mat3* rot)
{
    SetColliderRotation(self, rot);
    f32 heading = ArctangentOfRatio(rot->r[0].y, rot->r[0].x);
    self->heading = heading;
    self->stickHeading = heading;
    self->desc06()->buildHeadingMatrix(self);
}

// Copies the meshes as the base class does, then picks the vertex with the lowest z (stored as
// lowestVertex) and replaces the last vertex by a probe vertex probeDepth below it, in the
// collider's local frame; the probe vertex's index and its copy in world space are stored in
// probeIndex and probeVertex.
void CopyTurningColliderMeshesInFrame(TurningCollider* self, Collider* other, s32 mode)
{
    Mat4 world;
    Vec4 depth;
    s32 lowest = -1;
    s32 i = 0;
    CopyColliderMeshesInFrame(self, other, mode);
    BuildMatrixFromRotationAndTranslation(&self->worldPos, &self->worldRot, (Mat4A*)&world);
    f32 lowZ = TURNING_FLOAT_MAX;
    for (; i < self->mesh.vertCount; i++) {
        Vec4* vert = (Vec4*)self->mesh.verts + i;
        if (i == self->mesh.vertCount - 1) {
            Vu0::Vec low = Vu0::Vec::Of(((Vec4*)self->mesh.verts)[lowest]);
            Vu0::Q(depth) = Vu0::FromFloat(-self->probeDepth);
            Vu0::Q(*vert) = Vu0::MulAddX(low, Vu0::Vec::Of(g_unitZVector), Vu0::Vec::Of(depth)).q;
            self->probeIndex = i;
            Vec4* worldVert = (Vec4*)self->meshCopy.verts + i;
            self->probeVertex = (s32)worldVert;
            TransformByMatrixWithW((const Quad16*)&world, vert, 1.0f, worldVert);
        } else if (vert->z < lowZ) {
            lowZ = vert->z;
            lowest = i;
            self->lowestVertex = ((Vec4*)self->meshCopy.verts + i);
        }
    }
}

// Steps the collider, then applies its drive.
void StepTurningCollider(TurningCollider* self, f32 dt)
{
    StepCollider(self, dt);
    ApplyTurningColliderDrive(self);
}

// Turns the collider toward its heading matrix at the current frame's step (turnGain), then, when
// it follows a mesh, adds two constrained forces derived from cross products of its two angular
// vectors with the arm from the ground contact point (or the probe vertex) to its position.
void ApplyTurningColliderDrive(TurningCollider* self)
{
    TurnColliderTowardRotation(self, g_frameDt, &self->headingMatrix, &self->turnGain);
    if (self->followedMesh == 0) {
        return;
    }
    Vec4* pivot;
    if (self->groundContact != 0) {
        pivot = &self->groundContactPoint;
    } else {
        pivot = (Vec4*)self->probeVertex;
    }
    Vec4 arm;
    Vec4 force;
    Vec4 spinArm;
    Vu0::Q(arm) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(*pivot));
    Vu0::Q(force) = Vu0::Cross(Vu0::Q(self->angularAcceleration), Vu0::Q(arm));
    ConstrainColliderVector(self, &self->linearAnchor, &force, &force, 0);
    AddColliderForce(self, &force);
    Vu0::Q(spinArm) = Vu0::Cross(Vu0::Q(self->angularVelocity), Vu0::Q(arm));
    Vu0::Q(force) = Vu0::Cross(Vu0::Q(self->angularVelocity), Vu0::Q(spinArm));
    ConstrainColliderVector(self, &self->linearAnchor, &force, &force, 0);
    AddColliderForce(self, &force);
}

// True when the contact counts as ground for the collider: it follows a mesh, the contact normal
// faces up enough on its side (z signed for the side at least 0.7), and the contact was made at
// the probe vertex: as end 0 of a vertex-face or side contact, or as the vertex (end 1) of
// a sphere-vertex contact.
s32 IsTurningColliderGroundContact(TurningCollider* self, BodyContact* contact, s32 side)
{
    if (self->followedMesh == 0) {
        return 0;
    }
    if (contact->normal.z * g_contactSideSigns[side] < TURNING_GROUND_MIN_UP) {
        return 0;
    }
    // Only a contact made at the probe vertex counts
    s32 kind = contact->kind;
    switch (kind) {
    case CONTACT_KIND_VERTEX_FACE: {
        s32 result = 0;
        if (side == 0 && contact->featureEnd0 == self->probeVertex) {
            result = 1;
        }
        return result;
    }
    case CONTACT_KIND_SPHERE_VERTEX: {
        s32 result = 0;
        if (side == 1 && contact->featureEnd1 == self->probeVertex) {
            result = 1;
        }
        return result;
    }
    case TURNING_CONTACT_KIND_SIDE: {
        s32 result = 0;
        if (side == 0) {
            result = contact->featureEnd0 == self->probeVertex;
        }
        return result;
    }
    }
    return 0;
}

// The class's isGroundContact slot (IsTurningColliderGroundContact, IsPlayerGroundContact).
typedef s32 (*GroundContactTestFn)(TurningCollider* self, BodyContact* contact, s32 end);

// Gives the contact friction (g_turningColliderContactFriction) and no bounce when the class's
// isGroundContact accepts it, otherwise neither.
void ComputeTurningColliderContactValue(TurningCollider* self, BodyContact* out, s32 end)
{
    if (((GroundContactTestFn)self->desc06()->isGroundContact)(self, out, end)) {
        f32 friction = g_turningColliderContactFriction;
        out->bounce = 0;
        out->friction = friction;
    } else {
        out->friction = 0.0f;
        out->bounce = 0;
    }
}

// Slot 0x108 of class 0x06: the base collider's limit, which is none; the player and the agents
// override it.
void ClampTurningColliderContactLimit(TurningCollider* self, s32 flags, ContactLimit* limit)
{
    ClampColliderContactLimit(self, flags, limit);
}

// Does nothing; the base collider puts no extra limit on a contact.
void ClampColliderContactLimit(Collider* self, s32 flags, ContactLimit* limit)
{
}

// Builds the heading matrix: a rotation about Z by the heading.
void BuildTurningColliderHeadingMatrix(TurningCollider* self)
{
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &self->headingMatrix);
}

// Resolves the contact as ground when the class's isGroundContact accepts it.
void ResolveTurningColliderContact(TurningCollider* self, void* contact, s32 end)
{
    if (((GroundContactTestFn)self->desc06()->isGroundContact)(self, (BodyContact*)contact, end)) {
        ResolveTurningColliderGroundContact(self, (BodyContact*)contact, end);
    }
}

// Recomputes the collider's frame, then its heading weight: a quadratic curve of the angle
// between its facing and its heading, clamped to the unit range.
void RecomputeTurningColliderFrame(TurningCollider* self)
{
    RecomputeColliderFrame(self);
    f32 facing = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    f32 offset = __builtin_fabsf(WrapAngle(self->heading - facing));
    ValueRange* lim = &g_unitRange;
    Vec4* curve = &self->headingWeightCurve;
    f32 weight = self->headingWeightCurve.x + offset * (curve->y + offset * curve->z);
    f32 lo = lim->lo;
    f32 hi = lim->hi;
    if (weight < lo) {
        weight = lo;
    } else if (hi < weight) {
        weight = hi;
    }
    self->headingWeight = weight;
}

// A ramp's three words copied to the stack, read back as floats.
union RampCopy {
    ThreeWords words;
    f32 values[3];
};

// v less its part along the unit vector n.
static inline u128 RemoveAlong(u128 v, u128 n)
{
    return Vu0::Sub(v, Vu0::MulX(n, Vu0::Dot(v, n)));
}

// The ground contact's push along the collider's up axis (worldRot.r[2]) at end side: none when the
// collider has no ground vertex or no push speed; else the ends' closing speed over the
// contact's weight, raised to the ramp's value toward -probeDepth and eased toward the ramp's value
// toward rest. A contact deeper than 2 is first moved out to the ground vertex's height. The
// end's velocity then gains the push and the heading's velocity (headingMatrix times
// headingVelocity) less its part along the contact's normal, scaled by headingWeight.
//
// The frame (208 bytes: the ground push's weight at 32, the tail's weights at 64, out1 and
// out2 at 80 and 84) needs offset and closing declared at the top and the ramp copies at function scope
// after the ground push, live through the tail: the zero-push path jumps over them with a
// goto (docs/toolchain/stack-slots.md, "Ramp copies live through a tail: a goto over
// function-scope locals"). The tail is one expression, each weight before its vector, so the
// rotation's loads follow the weights in the insn stream and self dies at its first row
// (docs/toolchain/sched1.md, "Two weights' qmtc2s tied on priority").
void ResolveTurningColliderGroundContact(TurningCollider* self, BodyContact* contact, s32 side)
{
    Vec4 offset;
    Vec4 closing;
    f32 push;
    f32 weight;
    f32 cur;
    if (self->followedMesh == 0 || self->probeDepth == 0.0f) {
        push = 0.0f;
        goto apply;
    }
    // How far the contact's normal points along the collider's up axis
    weight = Vu0::ToFloat(Vu0::Dot(Vu0::Q(contact->normal), Vu0::Q(self->worldRot.r[2]))) * g_contactSideSigns[side];
    // A deep contact is first moved out to the probe vertex's height
    if (contact->depth < -2.0f) {
        f32 depth = contact->depth;
        u128 endPoint = Vu0::Q(contact->end[side].point);
        f32 reach = (depth + 1.0f) / weight;
        f32 ground = ((Vec4*)self->mesh.verts)[self->probeIndex].z + 10.0f;
        f32 lift = ground >? reach;
        Vu0::Q(contact->end[side].point) = Vu0::MulAddX(endPoint, Vu0::Q(self->worldRot.r[2]), Vu0::Scalar(-lift));
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(contact->end[0].point), Vu0::Q(contact->end[1].point));
        Vu0::StoreX(contact->depth, Vu0::Dot(Vu0::Q(offset), Vu0::Q(contact->normal)));
    }
    RampCopy restCopy;
    RampCopy sinkCopy;
    f32 out1;
    f32 out2;
    // The push: the ends' closing speed along the normal, raised to the sink ramp's speed toward
    // -probeDepth and eased toward the rest ramp's speed toward 0
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*(Vec4*)self->probeVertex), Vu0::Q(contact->end[side].point));
    Vu0::Q(closing) = Vu0::Sub(Vu0::Q(contact->end[0].velocity), Vu0::Q(contact->end[1].velocity));
    cur = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(offset), Vu0::Q(self->worldRot.r[2]))); // the probe's height above the end
    push = Vu0::ToFloatMoved(Vu0::Dot(Vu0::Q(closing), Vu0::Q(contact->normal))) / weight;
    restCopy.words = *(ThreeWords*)self->restRamp;
    sinkCopy.words = *(ThreeWords*)self->sinkRamp;
    restCopy.values[0] = restCopy.values[0] * self->gravityScale;
    sinkCopy.values[0] = sinkCopy.values[0] * self->gravityScale;
    ApproachValueWithRamp(cur, 0.0f, g_gameClock.dt, (RampProfile*)&restCopy, &out1);
    ApproachValueWithRamp(cur, -self->probeDepth, g_gameClock.dt, (RampProfile*)&sinkCopy, &out2);
    if (push < out2) {
        push = out2;
    }
    push = push + ClampToMagnitude(out1 - push, g_gameClock.dt * (sinkCopy.values[0] - sinkCopy.values[1]) / sinkCopy.values[2]);
apply:
    // The end's velocity gains the push along the up axis and the heading's velocity across the
    // normal
    ContactEnd* end = &contact->end[side];
    Vu0::Q(end->velocity) = Vu0::MulAddX2WeightFirst(Vu0::Vec::Of(end->velocity).q, Vu0::Scalar(-push), Vu0::Vec::Of(self->worldRot.r[2]).q, Vu0::ScalarAt(self->headingWeight), RemoveAlong(Vu0::RotateMembers(self->headingMatrix, Vu0::Vec::Of(self->headingVelocity).q), Vu0::Vec::Of(contact->normal).q));
}

// v made unit length, or fallback when v is shorter than 0.0001.
static inline Vu0::Vec NormalizeOrElse(Vu0::Vec v, Vu0::Vec fallback)
{
    u128 len = Vu0::Length(v.q);
    Vu0::Vec r;
    if (Vu0::ToFloatMoved(len) < 0.0001f) {
        r = fallback;
    } else {
        r.q = Vu0::DivX(v.q, len);
    }
    return r;
}

// Looks through the collider's contacts for ground (the class's isGroundContact says which count)
// and keeps the one the collider stands lowest above, recording its time, point, normal and part.
// If the collider follows a mesh it then drops its own part's contacts at the lowest or probe
// vertex that cannot stay, adds a horizontal side contact for each contact facing up and frees
// the dropped ones. The drop path is a label shared by two tests (a goto each).
void CollectTurningColliderContacts(TurningCollider* self)
{
    BodyContact* freed = 0;
    BodyContact* best = 0;
    f32 bestHeight = TURNING_FLOAT_MAX;
    self->groundContact = 0;
    // Pass 1: the ground contact is the one the collider stands the lowest above
    ContactRow* row = self->contacts->head;
    for (;;) {
        BodyContact* contact = row != 0 ? row->head : self->extraContacts;
        for (; contact != 0; contact = contact->next) {
            s32 j = (self != contact->end[0].body);
            if (((GroundContactTestFn)self->desc06()->isGroundContact)(self, contact, j) != 0) {
                Vec4 arm;
                Vu0::Q(arm) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(contact->end[1 - j].point));
                f32 height = Vu0::ToFloat(Vu0::Dot(Vu0::Q(arm), Vu0::Q(self->worldRot.r[2])));
                if (height < bestHeight) {
                    self->groundContact = 1;
                    bestHeight = height;
                    self->groundContactTime = g_gameClock.time;
                    self->groundContactPoint = contact->end[1 - j].point;
                    Vu0::Q(self->groundContactNormal) = Vu0::MulX(Vu0::Q(contact->normal), Vu0::ScalarAt(g_contactSideSigns[j]));
                    self->groundContactPart = contact->end[1 - j].part;
                    best = contact;
                }
            }
        }
        if (row == 0) {
            break;
        }
        row = row->next;
    }
    if (self->followedMesh == 0) {
        return;
    }
    // Pass 2, on the contacts of the collider's own part: drop those at the lowest vertex while
    // grounded and those at the probe vertex other than the ground contact; a contact facing up
    // adds a side contact (TURNING_CONTACT_KIND_SIDE) along its horizontal part
    row = self->contacts->head;
    for (;;) {
        BodyContact** link = row != 0 ? &row->head : &self->extraContacts;
        BodyContact* contact;
        while ((contact = *link) != 0) {
            s32 j = (self != contact->end[0].body);
            if (contact->end[j].part != self) {
                link = &contact->next;
                continue;
            }
            s32 kind = contact->kind;
            if ((kind == CONTACT_KIND_VERTEX_FACE && contact->featureEnd0 == (s32)self->lowestVertex) || (kind == CONTACT_KIND_SPHERE_VERTEX && contact->featureEnd1 == (s32)self->lowestVertex)) {
                if (self->groundContact != 0) {
                    goto drop;
                }
            } else {
                if ((kind == CONTACT_KIND_VERTEX_FACE && contact->featureEnd0 == self->probeVertex) || (kind == CONTACT_KIND_SPHERE_VERTEX && contact->featureEnd1 == self->probeVertex) ||
                    (kind == TURNING_CONTACT_KIND_SIDE && contact->featureEnd0 == self->probeVertex)) {
                    if (contact != best) {
                        goto drop;
                    }
                }
                if (kind == CONTACT_KIND_EDGE_EDGE || (j == 1 && (kind == CONTACT_KIND_VERTEX_FACE || kind == CONTACT_KIND_SPHERE_VERTEX || kind == CONTACT_KIND_SPHERE_EDGE || kind == CONTACT_KIND_SPHERE_FACE))) {
                    f32 sign = g_contactSideSigns[j];
                    if (0.0f < sign * contact->normal.z) {
                        // The side contact: the normal flattened to horizontal and the ends'
                        // separation along it
                        Vec4 sideNormal;
                        Vec4 separation;
                        Vec4 sidePoint;
                        Vu0::Vec signVec = Vu0::Vec::Scalar(sign);
                        *(Vu0::Vec*)&sideNormal = Vu0::MulX(Vu0::Vec::Of(contact->normal), signVec);
                        sideNormal.z = 0.0f;
                        Vu0::Q(sideNormal) = NormalizeOrElse(Vu0::Vec::Of(sideNormal), Vu0::Vec::Of(g_unitXVector)).q;
                        *(Vu0::Vec*)&separation = Vu0::Sub(Vu0::Vec::Of(contact->end[j].point), Vu0::Vec::Of(contact->end[1 - j].point));
                        Vu0::Vec dot = Vu0::Dot(Vu0::Vec::Of(separation), Vu0::Vec::Of(sideNormal));
                        f32 depth = Vu0::ToFloat(dot);
                        *(Vu0::Vec*)&sidePoint = Vu0::MulAddX(Vu0::Vec::Of(contact->end[1 - j].point), Vu0::Vec::Of(sideNormal),
                                                 Vu0::Vec::Scalar(depth));
                        CreatePooledContact(self, contact->end[1 - j].part, &sidePoint, &sideNormal, depth, TURNING_CONTACT_KIND_SIDE, 0, 0, &contact->next);
                    }
                }
            }

            link = &contact->next;
            continue;
        drop:
            *link = contact->next;
            contact->next = freed;
            freed = contact;
        }
        if (row == 0) {
            break;
        }
        *row->link = row->head;
        row = row->next;
    }
    FreePooledContactChain(self->world, freed);
}

// Adds a probe contact against the object (the filter and the output only; the other arguments
// are unused).
void CollideTurningColliderWithObject(TurningCollider* self, Collider* obj, void* unused2, void* unused3, void* filter,
                                      void* out)
{
    AddTurningColliderProbeContact(self, obj, filter, out);
}

// Tests the collider's probe vertex against another collider's tree and, if it hits, creates a
// pooled vertex-face contact (the probe vertex into the other's surface) or, for the other side of
// the span, a sphere-vertex contact with the normal and depth flipped. Does nothing when no mesh is
// followed.
void AddTurningColliderProbeContact(TurningCollider* self, Collider* obj, void* filter, void* out)
{
    if (self->followedMesh != 0) {
        ColliderSpan span;
        if (CollectColliderSpansInTree(obj, filter, &self->worldPos, (void*)self->probeVertex, 1, &span) > 0 && span.time[0] > 0.0f) {
            Vec4 diff;
            Vu0::Q(diff) = Vu0::Sub(Vu0::Q(*(Vec4*)self->probeVertex), Vu0::Q(span.q[0]));
            switch (span.spanKind) {
            // Entering the surface: the probe vertex into the other's face
            case PROBE_SPAN_ENTER: {
                f32 depth = Vu0::ToFloat(Vu0::Dot(Vu0::Q(diff), Vu0::Q(span.q[2])));
                CreatePooledContact(self, obj, (void*)self->probeVertex, &span.q[2], depth, CONTACT_KIND_VERTEX_FACE, (void*)self->probeVertex, span.entryFace, out);
                break;
            }
            // Leaving it: the other's face against the probe vertex, the normal flipped
            case PROBE_SPAN_LEAVE: {
                Vec4 minusOne;
                Vu0::Q(minusOne) = Vu0::FromFloat(-1.0f);
                Vu0::Q(span.q[2]) = Vu0::MulX(Vu0::Q(span.q[2]), Vu0::Q(minusOne));
                f32 flipped = Vu0::ToFloatViaBits(Vu0::Dot(Vu0::Q(diff), Vu0::Q(span.q[2])));
                flipped = -flipped;
                CreatePooledContact(obj, self, (void*)self->probeVertex, &span.q[2], flipped, CONTACT_KIND_SPHERE_VERTEX, 0, (void*)self->probeVertex, out);
                break;
            }
            }
        }
    }
}

// Turns the collider's spin toward its heading with the ramp and gives the new spin to the
// class's setSpin.
void TurnColliderTowardHeading(TurningCollider* self)
{
    Vec4 spin = self->angularVelocity;
    f32 facing = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    ApproachAngleWithRamp(facing, self->heading, 0.0f, &self->turnGain, &spin.z);
    self->desc02()->setSpin(self, &spin);
}

// Gives the rotation matrix of the collider turned toward its heading by at most limit
// (matrix), and the turn rate as a vector along Z (out).
void GetTurningColliderPose(TurningCollider* self, void* matrix, Vec4* out, f32 limit)
{
    f32 turn;
    f32 facing = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    f32 angle = ApproachAngleWithRamp(facing, self->heading, limit, &self->turnGain, &turn);
    BuildAxisAngleMatrix(&g_unitZVector, angle, (Mat3*)matrix);
    Vec4 turnRate;
    Vu0::Q(turnRate) = Vu0::FromFloatAt(turn);
    Vu0::Q(*out) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Q(turnRate));
}

// Resets the turn ramp (turnGain, turnEndSpeed, turnRampTime) from its defaults and scales it by
// scale (the ramp time by 1/sqrt(scale)).
void ScaleTurningColliderRamp(TurningCollider* self, f32 scale)
{
    *(ThreeWords*)&self->turnGain = *(ThreeWords*)g_turningColliderTurnRampDefaults;
    self->turnGain *= scale;
    self->turnEndSpeed *= scale;
    self->turnRampTime *= 1.0f / Fpu::Sqrt(scale);
}

// Sets the gravity scale (at least 0.1), rescaling the collider's mass and gravity vector by
// the change.
void SetTurningColliderGravityScale(TurningCollider* self, f32 scale)
{
    f32 clamped = TURNING_MIN_GRAVITY_SCALE;
    clamped >?= scale;
    SetColliderMass(self, self->mass * self->gravityScale / clamped);
    f32 ratio = clamped / self->gravityScale;
    Vec4 ratioVec;
    Vu0::Q(ratioVec) = Vu0::FromFloat(ratio);
    self->gravityScale = clamped;
    Vu0::Q(self->gravity) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Q(ratioVec));
}
