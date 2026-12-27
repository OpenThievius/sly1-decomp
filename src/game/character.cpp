// SPDX-License-Identifier: CC0-1.0
// The character: a body on legs that turns toward its heading, takes its collision mesh from a target
// shape (another collider's mesh) and stands on a probe vertex below it, places its feet on the ground
// and plays its footsteps.
#include "common.h"
#include "player.h"
#include "fpu.h"
#include "vu0.h"
#include "camera.h"
#include "object_link.h"
#include "level_data_ids.h"
#include "pose_source.h"
#include "pad_record.h"
#include "game_clock.h"
#include "heading_direction.h"
#include "ramp_profile.h"
#include "mesh_collision.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/collider_span.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/sound_system.h"
#include "functions/controllable.h"
#include "functions/character.h"
#include "functions/math_helpers.h"
#include "functions/world_contacts.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "math_constants.h"
#include "normalize.h"
#include "libm.h"
#include "scalar_math.h"
#include "sound_effect_id.h"

s32 g_lastFootstepSoundId;

// The time of a foot probe that has hit nothing: later than any hit.
#define FOOT_PROBE_NO_HIT F32_MAX
// How far below the hip a foot probe starts.
#define FOOT_PROBE_HIP_GAP 15.0f
#define CHARACTER_MIN_GRAVITY_SCALE 0.1f
// How far footsteps are heard, and within what distance at full volume.
#define FOOTSTEP_FAR_RANGE 1000.0f
#define FOOTSTEP_NEAR_RANGE 200.0f
#define FOOTSTEP_SOUND_COUNT (SOUND_EFFECT_FOOTSTEP_LAST - SOUND_EFFECT_FOOTSTEP_FIRST + 1)

// The sign that turns a contact's normal toward each of its two ends, the way that end is pushed.
f32 g_contactSideSigns[] = { 1.0f, -1.0f };
ObjectLink g_characterLinks[] = {
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, RIGHT_HAND_ID, offsetof(Character, rightHand) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, LEFT_HAND_ID, offsetof(Character, leftHand) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, LEFT_FOOT_TIP_ID, offsetof(Character, leftFootTip) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, RIGHT_FOOT_TIP_ID, offsetof(Character, rightFootTip) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, LEFT_ANKLE_ID, offsetof(Character, leftAnkle) },
    { OBJECT_LINK_OPTIONAL | OBJECT_LINK_NO_START, RIGHT_ANKLE_ID, offsetof(Character, rightAnkle) }
};
f32 g_characterBuoyancyFactor = 0.5f;
PaddedQuadratic g_characterHeadingWeightCurve = { { 1.0f, -1.0f, 0.0f } };
RampProfileHead g_characterRestRamp = { 3000.0f, 0.0f, 2.0f };
RampProfileHead g_characterSinkRamp = { 3000.0f, 0.0f, 0.25f };
f32 g_previousStickLevel = 0.0f;
f32 g_footstepSoundMinInterval = 0.1f;
f32 g_phaseTimeOffset = -0.033f;
RampProfileHead g_characterShapeRamp = { 300.0f, 0.0f, 0.25f };
f32 g_characterContactFriction = 1.5f;
f32 g_characterUnusedFactor = 2.0f;
f32 g_characterUnusedFrameTime = 0.033333335f;
RampProfileHead g_characterTurnRampDefaults = { 25.0f, 0.0f, 0.25f };

void InitCharacter(Character* self)
{
    InitControllable(self);
    self->gravityScale = 1.0f;
    self->buoyancyFactor = g_characterBuoyancyFactor;
    SetCharacterTurnRampScale(self, 1.0f);
    self->headingWeightCurve = g_characterHeadingWeightCurve;
    self->restRamp = g_characterRestRamp;
    self->sinkRamp = g_characterSinkRamp;
}

// Finds the parts of the character's rig. Its feet are the balls of the feet, or the ankles on a rig without
// them.
void StartCharacter(Character* self)
{
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_characterLinks), g_characterLinks);
    SetCharacterArmReachLimit(self, 1);
    if (self->leftFootTip) {
        self->leftFoot = self->leftFootTip;
    } else {
        self->leftFoot = self->leftAnkle;
    }
    if (self->rightFootTip) {
        self->rightFoot = self->rightFootTip;
    } else {
        self->rightFoot = self->rightAnkle;
    }
    CopyMat3(&self->headingMatrix, &g_identityMatrix);
}

// Whether the arms' chains keep the hands within their reach (SolveTwoBoneChain pulls a hand back when
// it is too far from the shoulder) or let the hands go where they are put, as on a hook.
void SetCharacterArmReachLimit(Character* self, s32 limit)
{
    if (self->rightHand) {
        LinkRecord* record = self->rightHand->linkRecord;
        if (record && (record->flags & LINK_TWO_SEGMENT_CHAIN)) {
            if (limit != 0) {
                record->chainFlags |= LINK_CHAIN_LIMIT_REACH;
            } else {
                record->chainFlags &= ~LINK_CHAIN_LIMIT_REACH;
            }
        }
    }
    if (self->leftHand) {
        LinkRecord* record = self->leftHand->linkRecord;
        if (record && (record->flags & LINK_TWO_SEGMENT_CHAIN)) {
            if (limit != 0) {
                record->chainFlags |= LINK_CHAIN_LIMIT_REACH;
            } else {
                // Bug: clears the right hand's flag, not the left's.
                self->rightHand->linkRecord->chainFlags &= ~LINK_CHAIN_LIMIT_REACH;
            }
        }
    }
}

// Builds the probe that finds the ground under a foot: it runs down the line of the leg from just
// below the hip to drop below the foot. A leg without a two-bone chain gets none.
void BuildFootProbe(Character*, PlacedObject* foot, PlacedObject*, PlacedObject* ankle, f32 drop, FootProbe* out)
{
    Vec4 target;
    Vec4 dir;
    out->valid = 0;
    if (!ankle->linkRecord || !(ankle->linkRecord->flags & LINK_TWO_SEGMENT_CHAIN)) {
        return;
    }
    // The direction from the hip to where the ankle is to go
    TransformPointBetweenFrames(ankle, NULL, &ankle->linkRecord->chainTarget, &target);
    Vu0::Q(dir) = Vu0::Sub(Vu0::Q(target), Vu0::Q(ankle->linkRecord->upperSegment->worldPos));
    f32 dist = NormalizeVector(dir, g_unitXVector) - FOOT_PROBE_HIP_GAP;
    out->length = dist;
    if (dist < 0.0001f) {
        return;
    }
    u128 base = Vu0::MulAddX(Vu0::Q(foot->worldPos), Vu0::Q(g_unitZVector), Vu0::Scalar(-drop));
    Vu0::Q(out->hipEnd) = Vu0::MulAddX(base, Vu0::Q(dir), Vu0::Scalar(-dist));
    out->valid = 1;
    Vu0::Q(out->footEnd) = base;
    out->span.time[0] = FOOT_PROBE_NO_HIT;
}

// Casts the foot probe against a collider the character meets and keeps the hit nearest the hip.
void KeepNearestFootProbeHit(Character*, Collider* collider, FaceTreeNode* node, FootProbe* probe)
{
    ColliderSpan spans[2];
    if (probe->valid == 0) {
        return;
    }
    s32 count = CollectColliderSpansInCut(collider, node, &probe->hipEnd, &probe->footEnd, ARRAY_COUNT(spans), spans);
    // Skip a surface the probe's end by the hip is already inside
    s32 first = 0;
    if (count > 0 && spans[0].time[0] == 0.0f) {
        first = 1;
    }
    if (first < count && spans[first].time[0] < probe->span.time[0]) {
        probe->span = spans[first];
    }
}

// Puts the foot on the ground its probe found and stops it, at the place of pivot, from moving into it.
// Uses the probe up.
void PlaceFootAtProbeHit(Character*, PlacedObject* pivot, PlacedObject* foot, FootProbe* probe)
{
    if (!probe->valid) {
        return;
    }
    probe->valid = 0;
    if (probe->span.time[0] == FOOT_PROBE_NO_HIT) {
        return;
    }
    Vec4 dir;
    Vec4 pos;
    // The foot moves up with the probe's foot end, less one unit so that this end stays in the ground
    Vu0::Q(dir) = Vu0::DivX(Vu0::Sub(Vu0::Q(probe->footEnd), Vu0::Q(probe->hipEnd)), Vu0::LoadScalar(probe->length));
    Vu0::Q(pos) = Vu0::Add(Vu0::Add(Vu0::Q(foot->worldPos), Vu0::Sub(Vu0::Q(probe->span.point[0]), Vu0::Q(probe->footEnd))),
                           Vu0::Q(dir));
    TransformPointBetweenFrames(NULL, foot->parent, &pos, &pos);
    foot->descriptor()->setPosition(foot, &pos);
    // Cancel the motion into the surface
    Vec4 vel;
    ComputeObjectMotionInFrame(foot, NULL, &pivot->worldPos, &vel, NULL, NULL, NULL);
    f32 normalSpeed = Vu0::ToFloat(Vu0::Dot(Vu0::Q(vel), Vu0::Q(probe->span.normal[0])));
    if (normalSpeed < 0.0f) {
        TransformDirectionBetweenFrames(NULL, foot->parent, &probe->span.normal[0], &dir);
        Vu0::Q(vel) = Vu0::MulAddX(Vu0::Q(foot->velocity), Vu0::Q(dir), Vu0::Scalar(-normalSpeed));
        foot->descriptor()->setVelocity(foot, &vel);
    }
}

void DrawCharacter(Character* self, Camera* camera, FadedTransform* transform)
{
    DrawCollider(self, camera, transform);
}

// Reads the heading the stick asks for, relative to the camera. A stick at rest, or fallen back by a quarter
// of its range or more since the last read, asks for the present heading.
void ReadCharacterStickHeading(Character* self, PadRecord* pad)
{
    g_previousStickLevel = MaxF(g_previousStickLevel - 0.25f, 0.0f);
    if (g_previousStickLevel < pad->leftStick.magnitude) {
        ComputeCameraRelativeStickHeading(g_camera, pad, CAMERA_RELATIVE_STICK_LEFT, &self->stickHeading);
    } else {
        self->stickHeading = self->heading;
    }
    g_previousStickLevel = self->stickLevel = pad->leftStick.magnitude;
}

// Advances the player's walk cycle to phase and plays a footstep when that puts a foot down: when the
// phase is in the half cycle after a step's cue and was in the half before it.
void PlayFootstepSound(Player* self, FootstepCues* cues, f32 phase)
{
    f32 oldPhase = self->stepPhase;
    self->stepPhase = phase;
    if (g_gameClock.time - self->stepSoundHoldTime < g_footstepSoundMinInterval) {
        return;
    }
    f32 volume;
    if (WrapModulo(self->stepPhase - cues->firstStep, 1.0f) < 0.5f
        && WrapModulo(oldPhase - cues->firstStep, 1.0f) > 0.5f) {
        volume = cues->firstVolume;
    } else if (WrapModulo(self->stepPhase - cues->secondStep, 1.0f) < 0.5f
               && WrapModulo(oldPhase - cues->secondStep, 1.0f) > 0.5f) {
        volume = cues->secondVolume;
    } else {
        return;
    }
    // Never the same sound twice in a row
    s32 sound = RandomIntInRange(SOUND_EFFECT_FOOTSTEP_FIRST, SOUND_EFFECT_FOOTSTEP_LAST);
    if (sound == g_lastFootstepSoundId) {
        sound = (sound - SOUND_EFFECT_FOOTSTEP_FIRST + 1) % FOOTSTEP_SOUND_COUNT + SOUND_EFFECT_FOOTSTEP_FIRST;
    }
    g_lastFootstepSoundId = sound;
    StartSoundEffect(sound, NULL, NULL, &self->worldPos, FOOTSTEP_FAR_RANGE, FOOTSTEP_NEAR_RANGE, volume, 0.0f, 0.0f, NULL, NULL);
    PlaySneakNote();
}

// Sets the velocity of each vertex of the mesh toward the same vertex of the target shape, as fast as the
// ramp allows.
void TrackTargetShapeVertexVelocities(Character* self)
{
    Collider* other = self->targetShape;
    if (!other) {
        return;
    }
    const Vec4* goal = other->mesh.verts;
    const Vec4* vert = self->mesh.verts;
    Vec4* vel = self->meshMotion->velocity;
    for (s32 left = other->mesh.vertCount; --left >= 0; goal++, vert++, vel++) {
        Vec4 localGoal;
        Vu0::Q(localGoal) = Vu0::Add(Vu0::Q(other->pos), Vu0::Rotate(other->rot, Vu0::Q(*goal)));
        for (s32 axis = 0; axis < 3; axis++) {
            f32 approached = ApproachValueWithRamp((*vert)[axis], localGoal[axis], g_gameClock.dt,
                                                   &g_characterShapeRamp, NULL);
            (*vel)[axis] = (approached - (*vert)[axis]) / g_gameClock.dt;
        }
    }
}

// Makes the mesh of other the shape the character takes (none for null). Vertices of the new shape that
// lie inside the present one are taken over at once, or every vertex if all is set; the others are moved
// there over the next frames. The two meshes are assumed to have the same number of faces.
void SetCharacterTargetShape(Character* self, Collider* other, s32 all)
{
    if (other == self->targetShape) {
        return;
    }
    s32 changed;
    if (!other) {
        changed = 1;
    } else {
        Vec4* velocities = self->meshMotion->velocity;
        Vec4* verts = self->mesh.verts;
        const Vec4* goals = other->mesh.verts;
        changed = 0;
        for (s32 i = 0; i < other->mesh.vertCount; i++) {
            Vu0::Vec goal = Vu0::Add(Vu0::Vec::Of(other->pos), Vu0::Rotate(other->rot, Vu0::Vec::Of(goals[i])));
            if (!all) {
                // Up to one unit in front of a face still counts as inside
                for (s32 j = 0; j < other->mesh.faceCount; j++) {
                    const MeshFace* face = &self->mesh.faces[j];
                    if (Vu0::ToFloat(Vu0::Dot(goal, Vu0::Vec::Of(face->normal))) - face->dist > 1.0f) {
                        goto nextVertex;
                    }
                }
            }
            changed = 1;
            Vu0::V(verts[i]) = goal;
            velocities[i] = g_zeroVector;
        nextVertex:;
        }
    }
    if (changed) {
        InvalidateContactState(self->world, self, CONTACT_STATE_SETTLED);
        if (self->meshMotion) {
            AdvanceColliderMeshMotion(self, 0.0f);
        }
    }
    self->targetShape = other;
}

void UpdateCharacter(Character* self, f32 dt)
{
    UpdateControllable(self, dt);
    TrackTargetShapeVertexVelocities(self);
}

// Contacts push a character but do not spin it.
s32 GetCharacterContactAnchorMode(Character* self)
{
    return ANCHOR_LOCKED;
}

// Works out the response to a contact with the angular anchor in the mode that the character's class asks for.
void ComputeCharacterImpulseResponse(Character* self, s32 flags, BodyContact* contact, s32 side,
                                     ActiveSetItem* item, ImpulseRow* rows)
{
    s32 old = self->angularAnchor.mode;
    self->angularAnchor.mode = self->descriptor()->getContactAnchorMode(self);
    ComputeColliderImpulseResponse(self, flags, contact, side, item, rows);
    self->angularAnchor.mode = old;
}

// Turns the character at once, its heading with it.
void SetCharacterRotation(Character* self, const Mat3* rot)
{
    SetColliderRotation(self, rot);
    self->stickHeading = self->heading = GetRotationHeading(*rot);
    self->descriptor()->buildHeadingMatrix(self);
}

// Copies the meshes, then finds the mesh's lowest vertex and makes its last vertex, a spare, the probe:
// probeDepth below the lowest, it feels for the ground under the body.
void CopyCharacterMeshesInFrame(Character* self, Collider* other, s32 extraVerts)
{
    Mat4A world;
    s32 lowest = -1;
    CopyColliderMeshesInFrame(self, other, extraVerts);
    BuildMatrixFromRotationAndTranslation(&self->worldPos, &self->worldRot, &world);
    f32 lowZ = F32_MAX;
    for (s32 i = 0; i < self->mesh.vertCount; i++) {
        Vec4* vert = &self->mesh.verts[i];
        if (i == self->mesh.vertCount - 1) {
            Vu0::Vec low = Vu0::Vec::Of(self->mesh.verts[lowest]);
            Vu0::V(*vert) = Vu0::MulAddX(low, Vu0::Vec::Of(g_unitZVector), Vu0::Vec::Scalar(-self->probeDepth));
            self->probeIndex = i;
            self->probeVertex = &self->meshCopy.verts[i];
            TransformByMatrixWithW(&world, vert, 1.0f, self->probeVertex);
        } else if (vert->z < lowZ) {
            lowZ = vert->z;
            lowest = i;
            self->lowestVertex = &self->meshCopy.verts[i];
        }
    }
}

void StepCharacter(Character* self, f32 dt)
{
    StepCollider(self, dt);
    ApplyCharacterSteering(self);
}

// Turns the character toward its heading about the point it stands on: with r the arm from that point to
// its center, the center accelerates by alpha x r and w x (w x r).
void ApplyCharacterSteering(Character* self)
{
    TurnColliderTowardRotation(self, g_gameClock.dt, &self->headingMatrix, &self->turnRamp);
    if (!self->targetShape) {
        return;
    }
    Vec4* pivot = GetStancePoint(self);
    Vec4 arm;
    Vu0::Q(arm) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(*pivot));
    Vec4 force;
    Vu0::Q(force) = Vu0::Cross(Vu0::Q(self->spinAcceleration), Vu0::Q(arm));
    ConstrainColliderVector(self, &self->linearAnchor, &force, &force, NULL);
    AddColliderForce(self, &force);
    Vec4 spinArm;
    Vu0::Q(spinArm) = Vu0::Cross(Vu0::Q(self->spin), Vu0::Q(arm));
    Vu0::Q(force) = Vu0::Cross(Vu0::Q(self->spin), Vu0::Q(spinArm));
    ConstrainColliderVector(self, &self->linearAnchor, &force, &force, NULL);
    AddColliderForce(self, &force);
}

// Whether the contact, seen from end side, is what the character stands on: its surface is flat enough
// and the probe vertex made it.
s32 IsCharacterGroundContact(Character* self, BodyContact* contact, s32 side)
{
    if (!self->targetShape) {
        return 0;
    }
    if (contact->normal.z * g_contactSideSigns[side] < FLOOR_MIN_NORMAL_Z) {
        return 0;
    }
    switch (contact->kind) {
    case CONTACT_KIND_VERTEX_FACE:
        return side == 0 && contact->featureEnd0.vertex == self->probeVertex;
    case CONTACT_KIND_SPHERE_VERTEX:
        return side == 1 && contact->featureEnd1.vertex == self->probeVertex;
    case CONTACT_KIND_ONE_SIDED:
        return side == 0 && contact->featureEnd0.vertex == self->probeVertex;
    }
    return 0;
}

// Only the ground holds a character's feet; it slides along everything else.
void ComputeCharacterContactMaterial(Character* self, BodyContact* out, s32 side)
{
    if (self->descriptor()->isGroundContact(self, out, side)) {
        out->friction = g_characterContactFriction;
        out->bounce = 0.0f;
    } else {
        out->friction = 0.0f;
        out->bounce = 0.0f;
    }
}

void ClampCharacterContactLimit(Character* self, s32 flags, ActiveSetItem* item)
{
    ClampColliderContactLimit(self, flags, item);
}

// A plain collider has no limit of its own.
void ClampColliderContactLimit(Collider* self, s32 flags, ActiveSetItem* item)
{
}

void BuildCharacterHeadingMatrix(Character* self)
{
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &self->headingMatrix);
}

void ResolveCharacterContact(Character* self, BodyContact* contact, s32 side)
{
    if (self->descriptor()->isGroundContact(self, contact, side)) {
        ResolveCharacterGroundContact(self, contact, side);
    }
}

// Recomputes the frame and the heading weight: how much of its velocity the character may use while it
// still faces away from its heading.
void RecomputeCharacterFrame(Character* self)
{
    RecomputeColliderFrame(self);
    f32 offset = fabsf(WrapAngle(self->heading - GetRotationHeading(self->rot)));
    self->headingWeight = g_unitRange.Limit(self->headingWeightCurve.Eval(offset));
}

// Adds to the character's end of a contact the velocity it walks with, against which friction moves the body:
// headingVelocity along the surface, as much of it as headingWeight says, and push against the up axis, so that the
// contact lifts the body at that speed.
static inline void AddWalkVelocity(Character* self, BodyContact* contact, s32 side, f32 push)
{
    ContactEnd* end = &contact->end[side];
    Vu0::Q(end->velocity) =
        Vu0::MulAddX2WeightFirst(Vu0::Vec::Of(end->velocity).q, Vu0::Scalar(-push),
                                 Vu0::Vec::Of(self->worldRot.r[2]).q, Vu0::LoadScalar(self->headingWeight),
                                 Vu0::PartAcross(Vu0::RotateVecRows(self->headingMatrix,
                                                                    Vu0::Vec::Of(self->headingVelocity).q),
                                                 Vu0::Vec::Of(contact->normal).q));
}

// Walks on the ground: gives the character's end of the contact the velocity it walks with, and has the contact lift
// the body at the speed that brings the probe vertex back to the surface.
void ResolveCharacterGroundContact(Character* self, BodyContact* contact, s32 side)
{
    Vec4 offset;
    Vec4 relativeVelocity;
    f32 push;
    f32 slope;
    f32 height;
    if (!self->targetShape || self->probeDepth == 0.0f) {
        // No probe to hold it at a height: it only walks
        push = 0.0f;
        goto walk;
    }
    slope = Vu0::ToFloat(Vu0::Dot(Vu0::Q(contact->normal), Vu0::Q(self->worldRot.r[2]))) * g_contactSideSigns[side];
    // A probe deep in the ground is first raised to one unit deep, but at most to 10 below the body's origin
    if (contact->depth < -MAX_CONTACT_PENETRATION) {
        u128 endPoint = Vu0::Q(contact->end[side].point);
        f32 reach = (contact->depth + 1.0f) / slope;
        f32 lift = MaxF(self->mesh.verts[self->probeIndex].z + 10.0f, reach);
        Vu0::Q(contact->end[side].point) = Vu0::MulAddX(endPoint, Vu0::Q(self->worldRot.r[2]), Vu0::Scalar(-lift));
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(contact->end[0].point), Vu0::Q(contact->end[1].point));
        Vu0::StoreX(contact->depth, Vu0::Dot(Vu0::Q(offset), Vu0::Q(contact->normal)));
    }
    // The speed the ends part at, no slower than the sink ramp asks for, then eased toward the speed
    // of the rest ramp
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*self->probeVertex), Vu0::Q(contact->end[side].point));
    Vu0::Q(relativeVelocity) = Vu0::Sub(Vu0::Q(contact->end[0].velocity), Vu0::Q(contact->end[1].velocity));
    height = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(self->worldRot.r[2])));
    push = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(relativeVelocity), Vu0::Q(contact->normal))) / slope;
    RampProfileHead restRamp;
    RampProfileHead sinkRamp;
    restRamp = self->restRamp;
    sinkRamp = self->sinkRamp;
    restRamp.maxSpeed *= self->gravityScale;
    sinkRamp.maxSpeed *= self->gravityScale;
    f32 restSpeed;
    f32 sinkSpeed;
    ApproachValueWithRamp(height, 0.0f, g_gameClock.dt, &restRamp, &restSpeed);
    ApproachValueWithRamp(height, -self->probeDepth, g_gameClock.dt, &sinkRamp, &sinkSpeed);
    if (push < sinkSpeed) {
        push = sinkSpeed;
    }
    push += ClampToMagnitude(restSpeed - push, g_gameClock.dt * (sinkRamp.maxSpeed - sinkRamp.endSpeed) / sinkRamp.rampTime);
walk:
    AddWalkVelocity(self, contact, side, push);
}

// Returns a contact's normal or its opposite, whichever way the contact pushes end[side].
static inline Vu0::Vec GetContactPushDirection(const BodyContact* contact, s32 side)
{
    Vu0::Vec sign = Vu0::Vec::LoadScalar(g_contactSideSigns[side]);
    return Vu0::MulX(Vu0::Vec::Of(contact->normal), sign);
}

// Records a contact as the ground the character stands on. The character is its end[side].
static inline void StandOnContact(Character* self, BodyContact* contact, s32 side)
{
    self->groundContact = 1;
    self->groundContactTime = g_gameClock.time;
    self->groundContactPoint = contact->end[1 - side].point;
    Vu0::V(self->groundContactNormal) = GetContactPushDirection(contact, side);
    self->groundContactPart = contact->end[1 - side].part;
}

// Whether this vertex of a mesh made the contact, on a face or on a sphere. A macro: its arguments are evaluated more
// than once.
#define IS_CONTACT_OF_VERTEX(contact, meshVertex) \
    (((contact)->kind == CONTACT_KIND_VERTEX_FACE && (contact)->featureEnd0.vertex == (meshVertex)) \
     || ((contact)->kind == CONTACT_KIND_SPHERE_VERTEX && (contact)->featureEnd1.vertex == (meshVertex)))

// Finds the ground among the character's contacts, the highest if there are several, and leaves the
// feet standing on that alone: other contacts at the lowest vertex or the probe are dropped. An edge, a corner or a
// sphere that the body leans on and that pushes it up also gets a contact that pushes level, so that it is not climbed.
void CollectCharacterContacts(Character* self)
{
    BodyContact* freed = NULL;
    // The ground is the highest of the contacts it can stand on, the one the body is the least height above. The
    // lists are those of the contact table's rows, and last the extra contacts
    BodyContact* ground = NULL;
    f32 leastHeight = F32_MAX;
    self->groundContact = 0;
    ContactRow* row = self->contacts->head;
    for (;;) {
        BodyContact* contact = row ? row->head : self->extraContacts;
        for (; contact; contact = contact->next) {
            s32 side = self != contact->end[0].body;
            if (!self->descriptor()->isGroundContact(self, contact, side)) {
                continue;
            }
            Vec4 arm;
            Vu0::Q(arm) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(contact->end[1 - side].point));
            f32 height = Vu0::ToFloat(Vu0::Dot(Vu0::Q(arm), Vu0::Q(self->worldRot.r[2])));
            if (height < leastHeight) {
                leastHeight = height;
                StandOnContact(self, contact, side);
                ground = contact;
            }
        }
        if (!row) {
            break;
        }
        row = row->next;
    }
    if (!self->targetShape) {
        return;
    }
    // Drop the other contacts at the feet, and add the level pushes
    row = self->contacts->head;
    for (;;) {
        BodyContact** link = row ? &row->head : &self->extraContacts;
        BodyContact* contact;
        while ((contact = *link)) {
            s32 side = self != contact->end[0].body;
            if (contact->end[side].part != self) {
                link = &contact->next;
                continue;
            }
            if (IS_CONTACT_OF_VERTEX(contact, self->lowestVertex)) {
                if (self->groundContact) {
                    goto drop;
                }
            } else if ((IS_CONTACT_OF_VERTEX(contact, self->probeVertex)
                        || (contact->kind == CONTACT_KIND_ONE_SIDED && contact->featureEnd0.vertex == self->probeVertex))
                       && contact != ground) {
                goto drop;
            } else if ((contact->kind == CONTACT_KIND_EDGE_EDGE
                        || (side == 1 && (contact->kind == CONTACT_KIND_VERTEX_FACE || contact->kind == CONTACT_KIND_SPHERE_VERTEX
                                       || contact->kind == CONTACT_KIND_SPHERE_EDGE || contact->kind == CONTACT_KIND_SPHERE_FACE)))
                       && g_contactSideSigns[side] * contact->normal.z > 0.0f) {
                // The body leans on an edge, a corner or a sphere that pushes it up as well: push it level there too
                Vec4 levelNormal;
                Vec4 separation;
                Vec4 levelPoint;
                Vu0::V(levelNormal) = GetContactPushDirection(contact, side);
                FlattenDirection(levelNormal, g_unitXVector);
                Vu0::V(separation) = Vu0::Sub(Vu0::Vec::Of(contact->end[side].point), Vu0::Vec::Of(contact->end[1 - side].point));
                f32 depth = Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(separation), Vu0::Vec::Of(levelNormal)));
                Vu0::V(levelPoint) = Vu0::MulAddX(Vu0::Vec::Of(contact->end[1 - side].point), Vu0::Vec::Of(levelNormal),
                                                  Vu0::Vec::Scalar(depth));
                CreatePooledContact(self, contact->end[1 - side].part, &levelPoint, &levelNormal, depth,
                                    CONTACT_KIND_ONE_SIDED, NULL, NULL, &contact->next);
            }
            link = &contact->next;
            continue;
        drop:
            MoveContact(contact, link, &freed);
        }
        if (!row) {
            break;
        }
        *row->mirrorHead = row->head;
        row = row->next;
    }
    FreePooledContactChain(self->world, freed);
}

void CollideCharacterWithObject(Character* self, Collider* obj, s32 nodeCount, FaceTreeNode* nodes, FaceTreeNode* tree,
                                BodyContact** contacts)
{
    AddCharacterProbeContact(self, obj, tree, contacts);
}

// Adds a contact at the probe vertex, as deep as it lies under the surface of obj, when the line to it from
// the character's center enters obj.
void AddCharacterProbeContact(Character* self, Collider* obj, FaceTreeNode* tree, BodyContact** contacts)
{
    if (!self->targetShape) {
        return;
    }
    ColliderSpan span;
    if (CollectColliderSpansInCut(obj, tree, &self->worldPos, self->probeVertex, 1, &span) > 0 && span.time[0] > 0.0f) {
        Vec4 diff;
        Vu0::Q(diff) = Vu0::Sub(Vu0::Q(*self->probeVertex), Vu0::Q(span.point[0]));
        switch (span.spanKind) {
        case SPAN_KIND_TREE: {
            f32 depth = Vu0::ToFloat(Vu0::Dot(Vu0::Q(diff), Vu0::Q(span.normal[0])));
            CreatePooledContact(self, obj, self->probeVertex, &span.normal[0], depth,
                                CONTACT_KIND_VERTEX_FACE, self->probeVertex, span.entryFace, contacts);
            break;
        }
        // A sphere: the sphere against the probe vertex, so the normal flips
        case SPAN_KIND_SPHERE: {
            Vu0::Q(span.normal[0]) = Vu0::Negate(Vu0::Q(span.normal[0]));
            f32 depth = -Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(diff), Vu0::Q(span.normal[0])));
            CreatePooledContact(obj, self, self->probeVertex, &span.normal[0], depth,
                                CONTACT_KIND_SPHERE_VERTEX, NULL, self->probeVertex, contacts);
            break;
        }
        }
    }
}

// Sets the character's spin so that it turns toward its heading.
void TurnCharacterTowardHeading(Character* self)
{
    Vec4 spin = self->spin;
    f32 facing = GetRotationHeading(self->rot);
    ApproachAngleWithRamp(facing, self->heading, 0.0f, &self->turnRamp, &spin.z);
    self->descriptor()->setSpin(self, &spin);
}

// The rotation the character will have in dt seconds as it turns toward its heading, and its spin then.
void GetCharacterRotationAt(Character* self, Mat3* rot, Vec4* spin, f32 dt)
{
    f32 turn;
    f32 facing = GetRotationHeading(self->rot);
    f32 angle = ApproachAngleWithRamp(facing, self->heading, dt, &self->turnRamp, &turn);
    BuildAxisAngleMatrix(&g_unitZVector, angle, rot);
    Vu0::Q(*spin) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::LoadScalar(turn));
}

// Sets how fast the character turns: the default ramp with its speeds times scale and its ramp time divided by
// the square root of scale.
void SetCharacterTurnRampScale(Character* self, f32 scale)
{
    self->turnRamp = g_characterTurnRampDefaults;
    self->turnRamp.maxSpeed *= scale;
    self->turnRamp.endSpeed *= scale;
    self->turnRamp.rampTime *= 1.0f / Fpu::Sqrt(scale);
}

// Sets the gravity scale (at least CHARACTER_MIN_GRAVITY_SCALE), multiplying the collider's gravity by the
// change and dividing its mass by it, so that its weight (mass times gravity) stays the same.
void SetCharacterGravityScale(Character* self, f32 scale)
{
    f32 clamped = MaxF(CHARACTER_MIN_GRAVITY_SCALE, scale);
    SetColliderMass(self, self->mass * self->gravityScale / clamped);
    Vu0::Q(self->gravity) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Scalar(clamped / self->gravityScale));
    self->gravityScale = clamped;
}
