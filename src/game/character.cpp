// SPDX-License-Identifier: CC0-1.0
// The character: a body on legs that turns toward its heading, takes its collision mesh from a target
// shape (another collider's mesh) and stands on a probe vertex below it, places its feet on the ground
// and plays its footsteps.
#include "common.h"
#include "controllable.h"
#include "fpu.h"
#include "vu0.h"
#include "camera.h"
#include "object_link.h"
#include "level_data_ids.h"
#include "pose_source.h"
#include "pad_record.h"
#include "game_clock.h"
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
#include "functions/arctangent_of_ratio.h"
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
// A contact that keeps a character out of a surface it does not stand on: the surface's normal
// flattened to horizontal (CollectCharacterContacts).
#define CONTACT_KIND_CHARACTER_SIDE 10
#define CHARACTER_MIN_GRAVITY_SCALE 0.1f
#define FOOTSTEP_SOUND_COUNT (SOUND_EFFECT_FOOTSTEP_LAST - SOUND_EFFECT_FOOTSTEP_FIRST + 1)

// The sign that turns a contact's normal away from each of its two ends.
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
Vec4 g_characterHeadingWeightCurve = { 1.0f, -1.0f, 0.0f, 0.0f };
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
    Mat3* headingMatrix = &self->headingMatrix;
    *headingMatrix = g_identityMatrix;
}

// Whether the arms' chains keep the hands within their reach (SolveTwoBoneChain pulls a hand back when
// it is too far from the shoulder) or let the hands go where they are put, as on a hook.
void SetCharacterArmReachLimit(Character* self, s32 limit)
{
    PlacedObject* rightHand = self->rightHand;
    if (rightHand) {
        LinkRecord* record = rightHand->linkRecord;
        if (record && (record->flags & LINK_TWO_SEGMENT_CHAIN) != 0) {
            if (limit != 0) {
                record->chainFlags |= LINK_CHAIN_LIMIT_REACH;
            } else {
                record->chainFlags &= ~LINK_CHAIN_LIMIT_REACH;
            }
        }
    }
    PlacedObject* leftHand = self->leftHand;
    if (leftHand) {
        LinkRecord* record = leftHand->linkRecord;
        if (record && (record->flags & LINK_TWO_SEGMENT_CHAIN) != 0) {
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
    LinkRecord* record = ankle->linkRecord;
    if (record && (record->flags & LINK_TWO_SEGMENT_CHAIN) != 0) {
        // The direction from the hip to where the ankle is to go
        TransformPointBetweenFrames(ankle, NULL, &record->chainTarget, &target);
        Vu0::Q(dir) = Vu0::Sub(Vu0::Q(target), Vu0::Q(ankle->linkRecord->upperSegment->worldPos));
        u128 len = Vu0::Length(Vu0::Q(dir));
        const Vec4* fallback = &g_unitXVector;
        if (Vu0::ToFloat(len) < 0.0001f) {
            dir = *fallback;
        } else {
            Vu0::Q(dir) = Vu0::DivX(Vu0::Q(dir), len);
        }
        f32 dist = Vu0::ToFpuFloat(len) - FOOT_PROBE_HIP_GAP;
        out->length = dist;
        if (dist < 0.0001f) {
            return;
        }
        u128 base = Vu0::MulAddX(Vu0::Q(foot->worldPos), Vu0::Q(g_unitZVector), Vu0::Scalar(-drop));
        u128 tip = Vu0::MulAddX(base, Vu0::Q(dir), Vu0::Scalar(-dist));
        Vu0::Q(out->hipEnd) = tip;
        out->valid = 1;
        Vu0::Q(out->footEnd) = base;
        out->span.time[0] = FOOT_PROBE_NO_HIT;
    }
}

// Casts the foot probe against a collider the character meets and keeps the hit nearest the hip.
void KeepNearestFootProbeHit(Character*, Collider* collider, FaceTreeNode* node, FootProbe* probe)
{
    ColliderSpan spans[2];
    if (probe->valid == 0) {
        return;
    }
    s32 count = CollectColliderSpansInCut(collider, node, &probe->hipEnd, &probe->footEnd, 2, spans);
    // Skip a surface the hip is already inside
    s32 first = 0;
    if (count > 0 && spans[0].time[0] == 0.0f) {
        first = 1;
    }
    if (first >= count) {
        return;
    }
    if (spans[first].time[0] < probe->span.time[0]) {
        probe->span = spans[first];
    }
}

// Puts the foot on the ground its probe found and stops it, at the place of pivot, from moving into it.
// Uses the probe up.
void PlaceFootAtProbeHit(Character*, PlacedObject* pivot, PlacedObject* foot, FootProbe* probe)
{
    Vec4 dir;
    Vec4 pos;
    Vec4 vel;
    if (probe->valid != 0) {
        probe->valid = 0;
        if (probe->span.time[0] != FOOT_PROBE_NO_HIT) {
            // The foot moves up with the probe's foot end, less one unit so that it stays in the ground
            u128 length = Vu0::LoadX(probe->length);
            Vu0::Set(vel, length);
            Vu0::Q(dir) = Vu0::DivX(Vu0::Sub(Vu0::Q(probe->footEnd), Vu0::Q(probe->hipEnd)), length);
            Vu0::Q(pos) = Vu0::Add(Vu0::Add(Vu0::Q(foot->worldPos),
                                            Vu0::Sub(Vu0::Q(probe->span.point[0]), Vu0::Q(probe->footEnd))),
                                   Vu0::Q(dir));
            TransformPointBetweenFrames(NULL, foot->parent, &pos, &pos);
            foot->descriptor()->setPosition(foot, &pos);
            // Cancel the motion into the surface
            ComputeObjectMotionInFrame(foot, NULL, &pivot->worldPos, &vel, NULL, NULL, NULL);
            f32 depth = Vu0::ToFloat(Vu0::Dot(Vu0::Q(vel), Vu0::Q(probe->span.normal[0])));
            if (depth < 0.0f) {
                TransformDirectionBetweenFrames(NULL, foot->parent, &probe->span.normal[0], &dir);
                const PlacedObjectDescriptor* desc = foot->descriptor();
                Vu0::Q(vel) = Vu0::MulAddX(Vu0::Q(foot->velocity), Vu0::Q(dir), Vu0::Scalar(-depth));
                desc->setVelocity(foot, &vel);
            }
        }
    }
}

void DrawCharacter(Character* self, Camera* camera, FadedTransform* transform)
{
    DrawCollider(self, camera, transform);
}

// Reads the heading the stick asks for, relative to the camera. A stick on its way back to the center
// is ignored: its direction means nothing any more.
void ReadCharacterStickHeading(Character* self, PadRecord* pad)
{
    g_previousStickLevel = MaxF(g_previousStickLevel - 0.25f, 0.0f);
    if (g_previousStickLevel < pad->stickMagnitude) {
        ComputeCameraRelativeStickHeading(g_camera, pad, CAMERA_RELATIVE_STICK_LEFT, &self->stickHeading);
    } else {
        self->stickHeading = self->heading;
    }
    f32 level = pad->stickMagnitude;
    self->stickLevel = level;
    g_previousStickLevel = level;
}

// Advances the player's walk cycle to phase and plays a footstep when that puts a foot down: when the
// phase is in the half cycle after a step's cue and was in the half before it.
void PlayFootstepSound(Player* self, FootstepCues* cues, f32 phase)
{
    f32 oldPhase = self->stepPhase;
    f32 volume;
    self->stepPhase = phase;
    if (g_gameClock.time - self->stepSoundHoldTime < g_footstepSoundMinInterval) {
        return;
    }
    if (WrapModulo(phase - cues->firstStep, 1.0f) < 0.5f && WrapModulo(oldPhase - cues->firstStep, 1.0f) > 0.5f) {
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
    StartSoundEffect(sound, NULL, NULL, &self->worldPos, 1000.0f, 200.0f, volume, 0.0f, 0.0f, NULL, NULL);
    PlaySneakNote();
}

// Sets the velocity of each vertex of the mesh toward the same vertex of the target shape, as fast as the
// ramp allows.
void TrackTargetShapeVertexVelocities(Character* self)
{
    Collider* other = self->targetShape;
    if (other) {
        Vec4* src = other->mesh.verts;
        Vec4* cur = self->mesh.verts;
        Vec4* dst = self->meshMotion->velocity;
        for (s32 i = other->mesh.vertCount; --i >= 0; ) {
            Vec4 world;
            Vu0::Q(world) = Vu0::Add(Vu0::Q(other->pos), Vu0::Rotate(other->rot, Vu0::Q(*src)));
            for (s32 axis = 0; axis < 3; axis++) {
                f32 approached = ApproachValueWithRamp((&cur->x)[axis], (&world.x)[axis], g_gameClock.dt,
                                                       &g_characterShapeRamp, NULL);
                (&dst->x)[axis] = (approached - (&cur->x)[axis]) / g_gameClock.dt;
            }
            src++;
            cur++;
            dst++;
        }
    }
}

// Makes the mesh of other the shape the character takes (none for null). Vertices of the new shape that
// lie inside the present one are taken over at once, or every vertex if all is set; the others are moved
// there over the next frames, so that the character does not grow into a wall.
void SetCharacterTargetShape(Character* self, Collider* other, s32 all)
{
    if (other == self->targetShape) {
        return;
    }
    s32 changed;
    if (!other) {
        changed = 1;
    } else {
        Vec4* vel = self->meshMotion->velocity;
        Vec4* out = self->mesh.verts;
        Vec4* in = other->mesh.verts;
        changed = 0;
        for (s32 i = 0; i < other->mesh.vertCount; i++) {
            Vu0::Vec point = Vu0::Add(Vu0::Vec::Of(other->pos), Vu0::Rotate(other->rot, Vu0::Vec::Of(in[i])));
            if (all == 0) {
                for (s32 j = 0; j < other->mesh.faceCount; j++) {
                    MeshFace* face = &self->mesh.faces[j];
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
    f32 heading = ArctangentOfRatio(rot->r[0].y, rot->r[0].x);
    self->heading = heading;
    self->stickHeading = heading;
    self->descriptor()->buildHeadingMatrix(self);
}

// Copies the meshes, then finds the mesh's lowest vertex and makes its last vertex, a spare, the probe:
// probeDepth below the lowest, it feels for the ground ahead of the body.
void CopyCharacterMeshesInFrame(Character* self, Collider* other, s32 mode)
{
    Mat4A world;
    Vec4 depth;
    s32 lowest = -1;
    s32 i = 0;
    CopyColliderMeshesInFrame(self, other, mode);
    BuildMatrixFromRotationAndTranslation(&self->worldPos, &self->worldRot, &world);
    f32 lowZ = F32_MAX;
    for (; i < self->mesh.vertCount; i++) {
        Vec4* vert = self->mesh.verts + i;
        if (i == self->mesh.vertCount - 1) {
            Vu0::Vec low = Vu0::Vec::Of(self->mesh.verts[lowest]);
            Vu0::Q(depth) = Vu0::FromFloat(-self->probeDepth);
            Vu0::Q(*vert) = Vu0::MulAddX(low, Vu0::Vec::Of(g_unitZVector), Vu0::Vec::Of(depth)).q;
            self->probeIndex = i;
            Vec4* worldVert = self->meshCopy.verts + i;
            self->probeVertex = worldVert;
            TransformByMatrixWithW(&world, vert, 1.0f, worldVert);
        } else if (vert->z < lowZ) {
            lowZ = vert->z;
            lowest = i;
            self->lowestVertex = self->meshCopy.verts + i;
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
    Vec4* pivot;
    if (self->groundContact != 0) {
        pivot = &self->groundContactPoint;
    } else {
        pivot = self->probeVertex;
    }
    Vec4 arm;
    Vec4 force;
    Vec4 spinArm;
    Vu0::Q(arm) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(*pivot));
    Vu0::Q(force) = Vu0::Cross(Vu0::Q(self->spinAcceleration), Vu0::Q(arm));
    ConstrainColliderVector(self, &self->linearAnchor, &force, &force, NULL);
    AddColliderForce(self, &force);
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
    case CONTACT_KIND_CHARACTER_SIDE:
        return side == 0 && contact->featureEnd0.vertex == self->probeVertex;
    }
    return 0;
}

// Only the ground holds a character's feet; it slides along everything else.
void ComputeCharacterContactMaterial(Character* self, BodyContact* out, s32 side)
{
    if (self->descriptor()->isGroundContact(self, out, side)) {
        f32 friction = g_characterContactFriction;
        out->bounce = 0;
        out->friction = friction;
    } else {
        out->friction = 0.0f;
        out->bounce = 0;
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
    f32 facing = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    f32 offset = fabsf(WrapAngle(self->heading - facing));
    self->headingWeight = g_unitRange.Limit(EvaluateQuadratic(&self->headingWeightCurve.x, offset));
}

// Removes from v its part along the unit vector n.
static inline u128 RemoveAlong(u128 v, u128 n)
{
    return Vu0::Sub(v, Vu0::MulX(n, Vu0::Dot(v, n)));
}

// Walks on the ground: adds to the character's end of the contact a velocity of its own, against which
// friction moves the body: headingVelocity along the surface, and along the up axis the speed that brings the
// probe vertex back to the surface.
void ResolveCharacterGroundContact(Character* self, BodyContact* contact, s32 side)
{
    Vec4 offset;
    Vec4 closing;
    f32 push;
    f32 slope;
    f32 height;
    if (!self->targetShape || self->probeDepth == 0.0f) {
        push = 0.0f;
        goto apply;
    }
    slope = Vu0::ToFloat(Vu0::Dot(Vu0::Q(contact->normal), Vu0::Q(self->worldRot.r[2]))) * g_contactSideSigns[side];
    // A probe deep in the ground is first moved out of it, but no higher than the body
    if (contact->depth < -2.0f) {
        f32 depth = contact->depth;
        u128 endPoint = Vu0::Q(contact->end[side].point);
        f32 reach = (depth + 1.0f) / slope;
        f32 highest = self->mesh.verts[self->probeIndex].z + 10.0f;
        f32 lift = MaxF(highest, reach);
        Vu0::Q(contact->end[side].point) = Vu0::MulAddX(endPoint, Vu0::Q(self->worldRot.r[2]), Vu0::Scalar(-lift));
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(contact->end[0].point), Vu0::Q(contact->end[1].point));
        Vu0::StoreX(contact->depth, Vu0::Dot(Vu0::Q(offset), Vu0::Q(contact->normal)));
    }
    // The speed the ends part at, no slower than the sink ramp asks for, then eased toward the speed
    // of the rest ramp
    Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*self->probeVertex), Vu0::Q(contact->end[side].point));
    Vu0::Q(closing) = Vu0::Sub(Vu0::Q(contact->end[0].velocity), Vu0::Q(contact->end[1].velocity));
    height = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(self->worldRot.r[2])));
    push = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(closing), Vu0::Q(contact->normal))) / slope;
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
apply:
    ContactEnd* end = &contact->end[side];
    Vu0::Q(end->velocity) =
        Vu0::MulAddX2WeightFirst(Vu0::Vec::Of(end->velocity).q, Vu0::Scalar(-push),
                                 Vu0::Vec::Of(self->worldRot.r[2]).q, Vu0::LoadScalar(self->headingWeight),
                                 RemoveAlong(Vu0::RotateVecRows(self->headingMatrix,
                                                                Vu0::Vec::Of(self->headingVelocity).q),
                                             Vu0::Vec::Of(contact->normal).q));
}

// Finds the ground among the character's contacts, the highest if there are several, and leaves the
// feet standing on that alone: other contacts at the lowest vertex or the probe are dropped, and a
// slope the body leans against also gets a contact that pushes level, so that it is not climbed.
void CollectCharacterContacts(Character* self)
{
    BodyContact* freed = NULL;
    BodyContact* best = NULL;
    f32 bestHeight = F32_MAX;
    self->groundContact = 0;
    ContactRow* row = self->contacts->head;
    for (;;) {
        BodyContact* contact = row ? row->head : self->extraContacts;
        for (; contact; contact = contact->next) {
            s32 side = (self != contact->end[0].body);
            if (self->descriptor()->isGroundContact(self, contact, side) != 0) {
                Vec4 arm;
                Vu0::Q(arm) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(contact->end[1 - side].point));
                f32 height = Vu0::ToFloat(Vu0::Dot(Vu0::Q(arm), Vu0::Q(self->worldRot.r[2])));
                if (height < bestHeight) {
                    self->groundContact = 1;
                    bestHeight = height;
                    self->groundContactTime = g_gameClock.time;
                    self->groundContactPoint = contact->end[1 - side].point;
                    Vu0::Q(self->groundContactNormal) = Vu0::MulX(Vu0::Q(contact->normal),
                                                                  Vu0::LoadScalar(g_contactSideSigns[side]));
                    self->groundContactPart = contact->end[1 - side].part;
                    best = contact;
                }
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
    row = self->contacts->head;
    for (;;) {
        BodyContact** link = row ? &row->head : &self->extraContacts;
        BodyContact* contact;
        while ((contact = *link)) {
            s32 side = (self != contact->end[0].body);
            if (contact->end[side].part != self) {
                link = &contact->next;
                continue;
            }
            s32 kind = contact->kind;
            if ((kind == CONTACT_KIND_VERTEX_FACE && contact->featureEnd0.vertex == self->lowestVertex)
                || (kind == CONTACT_KIND_SPHERE_VERTEX && contact->featureEnd1.vertex == self->lowestVertex)) {
                if (self->groundContact != 0) {
                    goto drop;
                }
            } else {
                if ((kind == CONTACT_KIND_VERTEX_FACE && contact->featureEnd0.vertex == self->probeVertex)
                    || (kind == CONTACT_KIND_SPHERE_VERTEX && contact->featureEnd1.vertex == self->probeVertex)
                    || (kind == CONTACT_KIND_CHARACTER_SIDE && contact->featureEnd0.vertex == self->probeVertex)) {
                    if (contact != best) {
                        goto drop;
                    }
                }
                if (kind == CONTACT_KIND_EDGE_EDGE
                    || (side == 1 && (kind == CONTACT_KIND_VERTEX_FACE || kind == CONTACT_KIND_SPHERE_VERTEX
                                   || kind == CONTACT_KIND_SPHERE_EDGE || kind == CONTACT_KIND_SPHERE_FACE))) {
                    f32 sign = g_contactSideSigns[side];
                    if (sign * contact->normal.z > 0.0f) {
                        Vec4 sideNormal;
                        Vec4 separation;
                        Vec4 sidePoint;
                        Vu0::Vec signVec = Vu0::Vec::Scalar(sign);
                        Vu0::Q(sideNormal) = Vu0::MulX(Vu0::Vec::Of(contact->normal), signVec).q;
                        sideNormal.z = 0.0f;
                        Vu0::Q(sideNormal) = NormalizeOrElse(Vu0::Vec::Of(sideNormal), Vu0::Vec::Of(g_unitXVector)).q;
                        Vu0::Q(separation) = Vu0::Sub(Vu0::Vec::Of(contact->end[side].point),
                                                      Vu0::Vec::Of(contact->end[1 - side].point)).q;
                        Vu0::Vec dot = Vu0::Dot(Vu0::Vec::Of(separation), Vu0::Vec::Of(sideNormal));
                        f32 depth = Vu0::ToFloat(dot);
                        Vu0::V(sidePoint) = Vu0::MulAddX(Vu0::Vec::Of(contact->end[1 - side].point), Vu0::Vec::Of(sideNormal),
                                                 Vu0::Vec::Scalar(depth));
                        CreatePooledContact(self, contact->end[1 - side].part, &sidePoint, &sideNormal, depth,
                                            CONTACT_KIND_CHARACTER_SIDE, NULL, NULL, &contact->next);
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

// Adds a contact where the line from the character's center to its probe vertex passes the surface of
// obj.
void AddCharacterProbeContact(Character* self, Collider* obj, FaceTreeNode* tree, BodyContact** contacts)
{
    if (self->targetShape) {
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
                Vec4 minusOne;
                Vu0::Q(minusOne) = Vu0::FromFloat(-1.0f);
                Vu0::Q(span.normal[0]) = Vu0::MulX(Vu0::Q(span.normal[0]), Vu0::Q(minusOne));
                f32 flipped = Vu0::ToFpuFloat(Vu0::Dot(Vu0::Q(diff), Vu0::Q(span.normal[0])));
                flipped = -flipped;
                CreatePooledContact(obj, self, self->probeVertex, &span.normal[0], flipped,
                                    CONTACT_KIND_SPHERE_VERTEX, NULL, self->probeVertex, contacts);
                break;
            }
            }
        }
    }
}

// Sets the character's spin so that it turns toward its heading.
void TurnCharacterTowardHeading(Character* self)
{
    Vec4 spin = self->spin;
    f32 facing = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    ApproachAngleWithRamp(facing, self->heading, 0.0f, &self->turnRamp, &spin.z);
    self->descriptor()->setSpin(self, &spin);
}

// The rotation the character will have in dt seconds as it turns toward its heading, and its spin then.
void GetCharacterRotationAt(Character* self, Mat3* rot, Vec4* spin, f32 dt)
{
    f32 turn;
    f32 facing = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    f32 angle = ApproachAngleWithRamp(facing, self->heading, dt, &self->turnRamp, &turn);
    BuildAxisAngleMatrix(&g_unitZVector, angle, rot);
    Vec4 turnRate;
    Vu0::Q(turnRate) = Vu0::LoadX(turn);
    Vu0::Q(*spin) = Vu0::MulX(Vu0::Q(g_unitZVector), Vu0::Q(turnRate));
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
    f32 clamped = CHARACTER_MIN_GRAVITY_SCALE;
    clamped = MaxF(clamped, scale);
    SetColliderMass(self, self->mass * self->gravityScale / clamped);
    f32 ratio = clamped / self->gravityScale;
    Vec4 ratioVec;
    Vu0::Q(ratioVec) = Vu0::FromFloat(ratio);
    self->gravityScale = clamped;
    Vu0::Q(self->gravity) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Q(ratioVec));
}
