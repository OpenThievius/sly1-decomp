// SPDX-License-Identifier: CC0-1.0
// The object groups (ObjectGroup), then Piranha Lake: the swamp skiff (SwampSkiff), its piranhas
// (Piranha) and the tiki torches (TikiTorch).
#include "common.h"
#include "ramp_profile.h"
#include "class_id.h"
#include "agent_state.h"
#include "scalar_math.h"
#include "oscillator.h"
#include "game_clock.h"
#include "object_event.h"
#include "attack_kind.h"
#include "controllable.h"
#include "vu0.h"
#include "object_finder.h"
#include "functions/agent.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/collider_span.h"
#include "functions/effect_spawner.h"
#include "functions/signal_repeater.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/object_properties.h"
#include "functions/oscillator.h"
#include "functions/chest_hunt.h"
#include "functions/placed_object.h"
#include "functions/point_graph.h"
#include "functions/climbable.h"
#include "functions/pose_source.h"
#include "functions/screen_element.h"
#include "functions/script_machine.h"
#include "functions/sound_system.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/character.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "functions/vector_math.h"
#include "functions/liquid_volume.h"
#include "list_walk.h"
#include "object_group.h"
#include "world.h"
#include "tiki_torch.h"
#include "point_object.h"
#include "effect_spawner.h"
#include "object_link.h"
#include "pose_source.h"
#include "shapes.h"
#include "camera.h"
#include "game_progress.h"
#include "screen_element.h"
#include "spawn_point.h"
#include "pad_record.h"
#include "mul_rotation.h"
#include "value_range.h"
#include "liquid_volume.h"
#include "functions/buffered_stream.h"
#include "functions/player.h"
#include "functions/assist_controller.h"
#include "functions/object_list.h"
#include "functions/world.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/class_descriptors.h"
#include "functions/game_clock.h"
#include "functions/game_progress.h"
#include "functions/global_tables.h"
#include "functions/screen_element_set.h"
#include "functions/swamp_skiff.h"
#include "math_constants.h"
#include "object_message.h"
#include "libm.h"
#include "level_data_ids.h"
#include "state_walker.h"

// The buttons that fire the flamethrower.
#define SWAMP_SKIFF_FIRE_BUTTONS (PAD_BUTTON_CROSS | PAD_BUTTON_SQUARE)

// A piranha's state from the time it leaps out of its spawn point until it is in the water. It is
// never hurt, so it has the agents' state for that to itself.
#define PIRANHA_STATE_ENTERING AGENT_STATE_HURT

// The most members a group is loaded with.
#define OBJECT_GROUP_MEMBER_CAPACITY 64

f32 g_swampSkiffAfloatTopSpeed = 2200.0f;
f32 g_swampSkiffAfloatPushStrength = 4000.0f;
f32 g_swampSkiffFloorTopSpeed = 2000.0f;
f32 g_swampSkiffFloorPushStrength = 4000.0f;
s32 g_swampSkiffMaxFuelShots = 5;
ObjectLink g_swampSkiffLoadLinks[] = {
    { 0, FLAMETHROWER_GRAPH_ID, offsetof(SwampSkiff, flamethrowerGraph) },
};
ObjectLink g_swampSkiffStartLinks[] = {
    { OBJECT_LINK_NO_START | OBJECT_LINK_SEARCH_UNATTACHED, SWAMP_SKIFF_RUN_OVER_ZONE_ID, offsetof(SwampSkiff, runOverZone) },
    { OBJECT_LINK_SEARCH_UNATTACHED, SWAMP_SKIFF_FLAME_ZONE_ID, offsetof(SwampSkiff, flameZone) },
    { 0, SWAMP_SKIFF_GROUND_PROBE0_ID, offsetof(SwampSkiff, groundProbes[0]) },
    { 0, SWAMP_SKIFF_GROUND_PROBE1_ID, offsetof(SwampSkiff, groundProbes[1]) },
    { 0, SWAMP_SKIFF_GROUND_PROBE2_ID, offsetof(SwampSkiff, groundProbes[2]) },
    { 0, SWAMP_SKIFF_GROUND_PROBE3_ID, offsetof(SwampSkiff, groundProbes[3]) },
    { 0, SWAMP_SKIFF_FLAME_REACH_POINT_ID, offsetof(SwampSkiff, flameReachPoint) },
    { OBJECT_LINK_NO_START, SWAMP_SKIFF_FLAMETHROWER_ID, offsetof(SwampSkiff, flamethrower) },
    { 0, SWAMP_SKIFF_FLAME_SPAWNER_ID, offsetof(SwampSkiff, flameSpawner) },
    { 0, SWAMP_SKIFF_SPRAY_SPAWNER_ID, offsetof(SwampSkiff, spraySpawner) },
    { OBJECT_LINK_NO_START, SWAMP_SKIFF_AHEAD_TARGET_ID, offsetof(SwampSkiff, aheadTarget) },
    { OBJECT_LINK_NO_START | OBJECT_LINK_SEARCH_UNATTACHED, SWAMP_SKIFF_AHEAD_FLAME_END_ID, offsetof(SwampSkiff, aheadFlameEnd) },
    { OBJECT_LINK_SEARCH_WORLD, SWAMP_SKIFF_STAGE_GRAPH_ID, offsetof(SwampSkiff, stageGraph) },
};
RampProfile g_swampSkiffTurnRamp = { { 7.0f, 0.0f, 0.1f }, 0.0f };
// The drive by the angle still to turn, and the drive and drag by the time since the skiff left the
// ground, in g_swampSkiffCoastTime.
PaddedQuadratic g_swampSkiffDriveTurnCurve = { { 3.0f, -2.0f, -1.0f } };
f32 g_swampSkiffCoastTime = 0.25f;
PaddedQuadratic g_swampSkiffCoastDriveCurve = { { 1.2f, -1.2f, 0.0f } };
f32 g_swampSkiffProbeTop = 60.0f;
f32 g_swampSkiffProbeBottom = -30.0f;
f32 g_swampSkiffTorchLookaheadTime = 0.25f;
f32 g_swampSkiffTorchMaxAngle = 0.7f;
f32 g_swampSkiffTorchSearchRange = 250.0f;
f32 g_swampSkiffTorchLightDelay = 0.25f;
f32 g_piranhaSpawnInterval = 0.5f;
f32 g_swampSkiffContactBounce = 0.2f;
f32 g_swampSkiffContactFriction = 0.1f;
f32 g_swampSkiffContactNormalGainBias = 1.3f;
SpringGains g_swampSkiffContactVelocityGain = { { 0.0f, 3.0f, 0.0f, 0.0f } };
SpringGains g_swampSkiffContactSpinGain = { { 0.0f, 0.75f, 0.0f, 0.0f } };
f32 g_piranhaMaxAcceleration = 5000.0f;
PaddedQuadratic g_piranhaAccelTurnCurve = { { 3.0f, -2.0f, -1.0f } };
f32 g_piranhaWanderMinDistance = 500.0f;
// A fleeing piranha's animation speed by its distance from the skiff, at no assist and at full
// assist.
PaddedQuadratic g_piranhaAnimSpeedCurve = { { 1.8f, -0.00024999998f, 0.0f } };
f32 g_piranhaAnimSpeedRange[] = { 1.1f, 1.6f };
PaddedQuadratic g_piranhaAssistAnimSpeedCurve = { { 1.4f, -0.005f, 0.0f } };
f32 g_piranhaAssistAnimSpeedRange[] = { 0.9f, 1.2f };
f32 g_piranhaLoseSightDistance = 2000.0f;
f32 g_piranhaSightDistance = 1100.0f;
ObjectLink g_tikiTorchLinks[] = {
    { 0, TIKI_TORCH_FLAME_ID, offsetof(TikiTorch, flame) },
    { 0, TIKI_TORCH_AIM_POINT_ID, offsetof(TikiTorch, aimPoint) },
    { OBJECT_LINK_SEARCH_UNATTACHED, TIKI_TORCH_FLAME_END_ID, offsetof(TikiTorch, flameEnd) },
};
// The level's swamp skiff.
SwampSkiff* g_swampSkiff = NULL;

void InitObjectGroup(ObjectGroup* self)
{
    InitPlacedObject(self);
    AppendToList(&self->world->objectGroups, self);
}

// Loads a group: its frame, its members, each a clone of one loaded before or a new object that
// reads itself, then what a level changes of single members (script scope, visibility, fade
// distance, properties). A group of one member also reads the objects attached to it.
void LoadObjectGroup(ObjectGroup* self, BufferedStream* stream)
{
    PlacedObject* members[OBJECT_GROUP_MEMBER_CAPACITY];
    ListFrame frame;
    PlacedObject* target;
    PlacedObject* object;
    s32 i;
    s32 id;
    PlacedObject* child;

    SetListLinkOffset(&self->members, offsetof(ObjectGroupMember, next));
    ReadStreamRotation(stream, &self->rot);
    ReadStreamVector3(stream, &self->pos);
    s32 memberCount = ReadStreamU8(stream);
    if (self->desc->recomputeFrame) {
        self->desc->recomputeFrame(self);
    }
    for (i = 0; i < memberCount; i++) {
        id = ReadStreamS16(stream);
        if (id == OBJECT_ID_NONE) {
            object = PopCloneFromBatch(self->world, ReadStreamS16(stream));
        } else {
            s32 objectId = ReadStreamS16(stream);
            object = (PlacedObject*)CreateObject(id, self->world, NULL, objectId, ReadStreamS16(stream));
            object->desc->load(object, stream);
            PushCloneBatch(self->world, object, ReadStreamS16(stream));
        }
        ObjectGroupMember* member = (ObjectGroupMember*)AllocateZeroedFrontMemory(sizeof(ObjectGroupMember));
        member->object = object;
        member->groupId = self->id;
        object->groupRecord = (ObjectGroupRecord*)member;
        AppendToList(&self->members, member);
        members[i] = object;
    }
    // Each override names a member, or an object under one, by its id.
    s32 overrideCount = ReadStreamU8(stream);
    for (s32 j = 0; j < overrideCount; j++) {
        target = NULL;
        f32 noFadeLimit = DEFAULT_OUTER_FADE_DISTANCE;
        id = ReadStreamS16(stream);
        for (i = 0; i < memberCount; i++) {
            object = members[i];
            if (object->id == id) {
                target = object;
            } else if (object->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
                target = (PlacedObject*)FindFirstObjectById(
                    self->world, OBJECT_SEARCH_DESCENDANTS | OBJECT_SEARCH_UNATTACHED, id, object);
            }
            if (target) {
                break;
            }
        }
        s32 scopeId = ReadStreamS16(stream);
        if (scopeId != OBJECT_ID_NONE) {
            ScriptScope* scope = GetScriptEntryScope(scopeId, self->world);
            if (target->scriptScope) {
                AddScriptScopeParent(scope, target->scriptScope);
            }
            target->scriptScope = scope;
        }
        s32 visibilityMask = ReadStreamU32(stream);
        if (target->desc->flags & CLASS_FLAG_PLACED_OBJECT) {
            target->visibilityMask = visibilityMask;
        }
        s32 fadeMode = ReadStreamS8(stream);
        if (fadeMode == PLACED_FADE_CULL_WHOLE) {
            target->fadeCullMode = fadeMode;
            target->outerFadeDistance = ReadStreamFloat(stream);
            if (target->outerFadeDistance == FADE_DISTANCE_UNSET) {
                target->outerFadeDistance = noFadeLimit;
            }
        }
        ReadPropertyRecords(target, stream);
    }
    for (i = 0; i < memberCount; i++) {
        object = members[i];
        if (object->desc->reframe) {
            object->desc->reframe(object, self);
        }
        object->desc->reparent(object, self->parent);
    }
    if (memberCount == 1) {
        ObjectList* list = &self->children;
        LoadChildObjects(self->world, self, stream);
        if (!IsListEmpty(list)) {
            BeginListWalk(&frame, list);
            object = members[0];
            while ((child = NextInList<PlacedObject>(&frame))) {
                child->desc->reparent(child, object);
            }
            EndListWalk(&frame);
        }
    }
    self->desc->removeFromParent(self);
    self->desc->addToParent(self);
}

// Copies a group whose members were copied before it: the copy's members are the objects under its
// parent whose group record is still the original's; a member with no copy is shared.
void CopyObjectGroup(ObjectGroup* self, ObjectGroup* src)
{
    ObjectGroupListLink groupLink = self->groupLink;
    CopyPlacedObject(self, src);
    self->groupLink = groupLink;
    ObjectList oldMembers = self->members;
    ClearList(&self->members);
    ListFrame frame;
    for (ObjectGroupMember* oldMember = (ObjectGroupMember*)oldMembers.head; oldMember; oldMember = oldMember->next) {
        PlacedObject* copy;
        for (copy = (PlacedObject*)self->parent->children.head; copy; copy = (PlacedObject*)copy->next) {
            if (copy->groupRecord == (ObjectGroupRecord*)oldMember) {
                break;
            }
        }
        ObjectGroupMember* member = (ObjectGroupMember*)AllocateZeroedFrontMemory(sizeof(ObjectGroupMember));
        member->groupId = self->id;
        if (copy) {
            member->object = copy;
            copy->groupRecord = (ObjectGroupRecord*)member;
        } else {
            member->object = oldMember->object;
        }
        AppendToList(&self->members, member);
    }
}

void StartObjectGroup(ObjectGroup* self)
{
    StartPlacedObject(self);
    self->desc->removeFromParent(self);
}

void InitSwampSkiff(SwampSkiff* self)
{
    InitControllable(self);
    self->lastGroundTime = -10.0f;
    self->groundNormal = g_unitZVector;
    self->timeLimit = 120.0f;
    self->pushStrength = g_swampSkiffFloorPushStrength;
    self->topSpeed = g_swampSkiffFloorTopSpeed;
    SetListLinkOffset(&self->usedSpawnPoints, offsetof(SpawnPoint, link));
    SetListLinkOffset(&self->freeSpawnPoints, offsetof(SpawnPoint, link));
    g_swampSkiff = self;
}

void LoadSwampSkiff(SwampSkiff* self, BufferedStream* stream)
{
    LoadCollider(self, stream);
    ResolveObjectLinks(self, ARRAY_COUNT(g_swampSkiffLoadLinks), g_swampSkiffLoadLinks);
}

// Starts the skiff: the walkers of its flamethrower and of the game's stage, what turns the
// flamethrower, the level's piranhas and their spawn points.
void StartSwampSkiff(SwampSkiff* self)
{
    SpawnPoint* spawnPoints[32];
    StartPlacedObject(self);
    ResolveObjectLinks(self, ARRAY_COUNT(g_swampSkiffStartLinks), g_swampSkiffStartLinks);
    self->heading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
    self->flamethrowerWalker = CreateStateWalker(self->flamethrowerGraph, self, STATE_WALKER_KEY_NONE,
                                                 ANIMATION_PLAYER_FOLLOW_CURVES);

    self->flamethrowerAim = (TargetAimPoseSource*)CreatePoseSource(self->world, self->flamethrower,
                                                                   &g_targetAimPoseSourceMethods);
    self->flamethrowerAim->rotationMode = POSE_SOURCE_MODE_SNAP;
    InsertPoseSource(self->flamethrower, self->flamethrowerAim);
    self->flamethrowerAim->hasTarget = 1;
    self->flamethrowerAim->target = self->aheadTarget;
    self->flamethrowerAim->point = g_zeroVector;
    // Count the piranhas, then gather them into an array of that size.
    self->piranhaCount = GatherObjectsOfClass(self->world,
                                              OBJECT_SEARCH_WORLD | OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_TRUE_COUNT,
                                              CLASS_PIRANHA_AGENT, NULL, 0, NULL);
    self->piranhas = (Piranha**)AllocateFrontMemory(self->piranhaCount * sizeof(Piranha*));
    self->piranhaCount = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD | OBJECT_SEARCH_UNATTACHED,
                                              CLASS_PIRANHA_AGENT, NULL,
                                              self->piranhaCount, self->piranhas);
    s32 spawnPointCount = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_SPAWN_POINT, NULL,
                                               ARRAY_COUNT(spawnPoints), spawnPoints);
    for (s32 i = 0; i < spawnPointCount; i++) {
        AppendToList(&self->freeSpawnPoints, spawnPoints[i]);
    }
    self->stageWalker = CreateStateWalker(self->stageGraph, NULL, STATE_WALKER_KEY_NONE, 0);
    AddStateWalkerListener(self->stageWalker, self);
}

// Turns rot by tilt.
static inline void TiltRotation(Mat3& rot, const Mat3& tilt)
{
    u128 tilt0 = Vu0::Q(tilt.r[0]);
    u128 tilt1 = Vu0::Q(tilt.r[1]);
    u128 tilt2 = Vu0::Q(tilt.r[2]);
    Vec4 row0;
    Vec4 row1;
    Vec4 row2;
    Mat3 tilted;
    u128 tilted0 = Vu0::RotateRows(tilt0, tilt1, tilt2, Vu0::Q(rot.r[0]));
    Vu0::Set(tilted.r[0], tilted0);
    Vu0::Set(row0, tilted0);
    u128 tilted1 = Vu0::RotateRows(tilt0, tilt1, tilt2, Vu0::Q(rot.r[1]));
    Vu0::Set(tilted.r[1], tilted1);
    Vu0::Set(row1, tilted1);
    u128 tilted2 = Vu0::RotateRows(tilt0, tilt1, tilt2, Vu0::Q(rot.r[2]));
    Vu0::Set(tilted.r[2], tilted2);
    Vu0::Set(row2, tilted2);
    rot = tilted;
}

// Turns the skiff toward its heading, tilted onto the ground, and drives it that way, the less the
// further it still has to turn. The drag grows with the square of the speed, so that a full push
// tops out at topSpeed. Both fade once it is off the ground.
void StepSwampSkiff(SwampSkiff* self, f32 dt)
{
    Mat3 goal;
    Mat3 tilt;

    StepCollider(self, dt);
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &goal);
    BuildShortestArcRotation(&g_unitZVector, &self->groundNormal, &tilt);
    TiltRotation(goal, tilt);
    TurnColliderTowardRotation(self, dt, &goal, &g_swampSkiffTurnRamp.ramp);

    Mat3 upright;
    Mat3 uprightRot;
    Mat3 drive;
    RotateMatrixUpright(&self->rot, &upright, &uprightRot);
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &drive);
    drive = ComputeRotationInFrame(upright, drive);
    Vec4 force;
    f32 turn = fabsf(WrapAngle(ArctangentOfRatio(uprightRot.r[0].y, uprightRot.r[0].x) - self->heading));
    f32 turnScale = g_unitRange.Limit(g_swampSkiffDriveTurnCurve.Eval(turn));
    f32 coasted = (g_gameClock.time - self->lastGroundTime) / g_swampSkiffCoastTime;
    f32 groundScale = g_unitRange.Limit(g_swampSkiffCoastDriveCurve.Eval(coasted));
    Vu0::Q(force) = Vu0::MulX(Vu0::Q(drive.r[0]), Vu0::Scalar(turnScale * groundScale * self->push));
    AddColliderForce(self, &force);

    Vec4 velocity;
    velocity = self->velocity;
    velocity.z = 0.0f;
    Vu0::Q(force) = Vu0::MulX(Vu0::Q(velocity),
                              Vu0::Scalar(-self->pushStrength / (self->topSpeed * self->topSpeed) * groundScale
                                          * Vu0::ToFloat(Vu0::Length(Vu0::Q(velocity)))));
    AddColliderForce(self, &force);
}

// Returns whether the skiff can lie on a collider: any but its own parts and the untouchable ones, though the
// water, which is untouchable, does count.
s32 CanColliderCarrySwampSkiff(void* root, Collider* collider)
{
    if (collider->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) {
        if (!IsObjectOfKind(collider, CLASS_LIQUID_VOLUME)) {
            return 0;
        }
    }
    return collider->root != root;
}

// Updates the skiff's top speed and push for what it lies on, and its ground normal, the mean of the slopes
// under its four probes.
void UpdateSwampSkiff(SwampSkiff* self, f32 dt)
{
    Vec4 sum;
    Vec4 probePos;
    Vec4 bottom;
    Vec4 top;
    ColliderSpan span;
    Vec4 normal;
    s32 colliderCount;
    Collider** colliders;

    UpdateControllable(self, dt);
    if (FindColliderFloorContact(self, 0, NULL)) {
        self->lastGroundTime = g_gameClock.time;
        self->topSpeed = g_swampSkiffFloorTopSpeed;
        self->pushStrength = g_swampSkiffFloorPushStrength;
    } else if (self->liquid) {
        self->lastGroundTime = g_gameClock.time;
        self->topSpeed = g_swampSkiffAfloatTopSpeed;
        self->pushStrength = g_swampSkiffAfloatPushStrength;
    }
    sum = g_zeroVector;
    for (u32 i = 0; i < SWAMP_SKIFF_GROUND_PROBE_COUNT; i++) {
        ConvertPositionToWorld(self->groundProbes[i], &probePos);
        top = probePos;
        bottom = probePos;
        top.z += g_swampSkiffProbeTop;
        bottom.z += g_swampSkiffProbeBottom;
        PushBackMemoryMark();
        GatherCollidersInBox(self->world, NULL, &top, &bottom, CanColliderCarrySwampSkiff, self, &colliderCount, &colliders);
        Collider* hit = FindFirstColliderOnSegment(NEAREST_SPAN_LEAVING, &top, &bottom, colliderCount, colliders, &span);
        if (hit) {
            normal = span.normal[0];
            // The waves turn the surface.
            if (IsObjectOfKind(hit, CLASS_LIQUID_VOLUME) && hit->model.oscillatedParts) {
                Vec4 offsets[3];    // two offsets along the surface, then the normal
                offsets[2] = normal;
                BuildPerpendicularPair(&offsets[2], offsets, &g_unitXVector, &g_unitZVector);
                ComputeOscillatorDisplacement(hit->model.oscillatedParts->oscillator, MIN_WAVELENGTH_FELT, &span.point[0],
                                              offsets, NULL, offsets, NULL);
                Vu0::Set(normal, Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(offsets[0]), Vu0::Q(offsets[1])),
                                                  Vu0::Q(g_unitZVector)));
            }
            // Too steep to lie on: a wall it runs into.
            if (normal.z < FLOOR_MIN_NORMAL_Z) {
                normal = self->groundNormal;
            }
        } else {
            normal = self->groundNormal;
        }
        Vu0::Q(sum) = Vu0::MulAddX(Vu0::Q(sum), Vu0::Q(normal), Vu0::Scalar(1.0f / SWAMP_SKIFF_GROUND_PROBE_COUNT));
        PopBackMemoryMark();
    }
    Vu0::Q(self->groundNormal) = Vu0::DivX(Vu0::Q(sum), Vu0::Length(Vu0::Q(sum)));
    ResetRootRestFrames(self);
}

// Returns the unlit torch to aim the flamethrower at: the one its reach point passes nearest to within the
// lookahead time, near enough and ahead of the skiff, or null when there is no such torch.
TikiTorch* FindUnlitTorchAhead(SwampSkiff* self)
{
    TikiTorch* torches[64];
    Mat3 headingRot;
    Vec4 skiffAhead;
    Vec4 reachNow;
    Vec4 reachAhead;
    Vec4 reachMove;
    TikiTorch* best = NULL;
    BuildAxisAngleMatrix(&g_unitZVector, self->heading, &headingRot);
    Vu0::Q(skiffAhead) = Vu0::MulAddX(Vu0::Vec::Of(self->pos), Vu0::Vec::Of(self->velocity),
                                      Vu0::Vec::LoadScalar(g_swampSkiffTorchLookaheadTime)).q;
    ConvertPositionToWorld(self->flameReachPoint, &reachNow);
    Vu0::Q(reachAhead) = Vu0::Add(Vu0::Rotate(headingRot, Vu0::Vec::Of(self->flameReachPoint->pos)),
                                  Vu0::Vec::Of(skiffAhead)).q;
    Vu0::Q(reachMove) = Vu0::Sub(Vu0::Vec::Of(reachAhead), Vu0::Vec::Of(reachNow)).q;
    f32 nearest = g_swampSkiffTorchSearchRange;
    s32 torchCount = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_TIKI_TORCH, NULL,
                                          ARRAY_COUNT(torches), torches);
    for (s32 i = 0; i < torchCount; i++) {
        Vec4 framePos;
        Mat3 frameRot;
        Vec4 aimNow;
        Vec4 aimAhead;
        Vec4 toAim;
        f32 distance;
        f32 segmentT;
        TikiTorch* torch = torches[i];
        if (torch->lit != 0) {
            continue;
        }
        // The way the torch goes as seen from the moving reach point.
        ComputeObjectFrameAhead(torch->aimPoint->parent, NULL, g_swampSkiffTorchLookaheadTime, &framePos,
                                 &frameRot, NULL, NULL);
        ConvertPositionToWorld(torch->aimPoint, &aimNow);
        Vu0::Q(aimNow) = Vu0::Add(Vu0::Vec::Of(aimNow), Vu0::Vec::Of(reachMove)).q;
        Vu0::Q(aimAhead) = Vu0::Add(Vu0::Rotate(frameRot, Vu0::Vec::Of(torch->aimPoint->pos)), Vu0::Vec::Of(framePos)).q;
        MeasurePointToSegment(&reachAhead, &aimNow, &aimAhead, &segmentT, &distance);
        if (distance < nearest) {
            Vu0::Q(toAim) = Vu0::Sub(Vu0::Q(aimNow), Vu0::Q(self->worldPos));
            if (fabsf(WrapAngle(ArctangentOfRatio(toAim.y, toAim.x) - self->heading)) > g_swampSkiffTorchMaxAngle) {
                continue;
            }
            nearest = distance;
            best = torch;
        }
    }
    return best;
}

// Out of time: raises the assist level, the more the more torches were left.
void RaiseAssistForSwampSkiffFailure(SwampSkiff* self)
{
    f32 litShare = ClampBetween((f32)self->litTorchCount / (f32)self->torchCount, 0.0f, 1.0f);
    RaiseAssistForFailure(&g_assistController, 1.0f - litShare * 0.8f);
}

// Loses the game when its timer runs out, unless the last torch was just lit.
void EndSwampSkiffOnTimeout(TimerElement* timer, s32 event)
{
    if (event == TIMER_EVENT_EXPIRED && g_swampSkiff->stageWalker) {
        s32 targetStage;
        s32 stage;
        GetStateWalkerTargetKey(g_swampSkiff->stageWalker, &targetStage);
        GetStateWalkerCurrentKey(g_swampSkiff->stageWalker, &stage);
        if (targetStage != SWAMP_SKIFF_STAGE_WON && stage != SWAMP_SKIFF_STAGE_WON) {
            SetStateWalkerTarget(g_swampSkiff->stageWalker, SWAMP_SKIFF_STAGE_TIMED_OUT);
            RaiseAssistForSwampSkiffFailure(g_swampSkiff);
        }
    }
}

void HandleSwampSkiffActivation(SwampSkiff* self, s32 active)
{
    HandleControllableActivation(self, active);
}

// Drives the skiff from the pad: the left stick steers and pushes it; Cross or Square fires the
// flamethrower, which spends a shot of fuel, turns to a torch ahead and lights it a moment later.
// Lighting the last torch wins the game.
void ControlSwampSkiff(SwampSkiff* self, PadRecord* pad, f32 dt)
{
    s32 currentKey;
    s32 targetKey;
    s32 stageKey;
    s32 stageTarget;
    s32 stageNow;
    Vec4 aimPos;
    Vec4 toAim;

    if (pad->stickMagnitude > 0.0f) {
        ComputeCameraRelativeStickHeading(g_camera, pad, CAMERA_RELATIVE_STICK_LEFT, &self->heading);
    }
    self->push = pad->stickMagnitude * self->pushStrength;
    if (pad->pressed & SWAMP_SKIFF_FIRE_BUTTONS) {
        GetStateWalkerCurrentKey(self->flamethrowerWalker, &currentKey);
        GetStateWalkerTargetKey(self->flamethrowerWalker, &targetKey);
        if (currentKey == FLAMETHROWER_KEY_READY && targetKey == currentKey && self->fuelShots > 0) {
            self->targetTorch = NULL;
            self->flameSpawner->settings->output.particles.endSource = self->aheadFlameEnd;
            SetStateWalkerTarget(self->flamethrowerWalker, FLAMETHROWER_KEY_FIRING);
            self->fuelShots--;
            self->fireTime = g_gameClock.time;
        }
    }
    TikiTorch* lighting = self->targetTorch;
    if (lighting && self->fireTime + g_swampSkiffTorchLightDelay < g_gameClock.time) {
        lighting->lit = 1;
        BaseObject* flame = self->targetTorch->flame;
        flame->desc->addToParent(flame);
        BaseObject* flameSpawner = self->flameSpawner;
        flameSpawner->desc->removeFromParent(flameSpawner);
        self->litTorchCount++;
        if (self->litTorchCount >= self->torchCount && self->stageWalker) {
            GetStateWalkerCurrentKey(self->stageWalker, &stageKey);
            GetStateWalkerTargetKey(self->stageWalker, &stageTarget);
            if (stageKey != SWAMP_SKIFF_STAGE_TIMED_OUT && stageTarget != SWAMP_SKIFF_STAGE_TIMED_OUT) {
                SetStateWalkerTarget(self->stageWalker, SWAMP_SKIFF_STAGE_WON);
            }
            StopTimer(&g_timerElement);
        }
        self->targetTorch = NULL;
    }
    // While the flames are out, turn them to a torch ahead.
    if (IsObjectAttached(self->flameSpawner)) {
        if (!self->targetTorch) {
            self->targetTorch = FindUnlitTorchAhead(self);
            if (self->targetTorch) {
                ConvertPositionToWorld(self->targetTorch->aimPoint, &aimPos);
                Vu0::Q(toAim) = Vu0::Sub(Vu0::Q(aimPos), Vu0::Q(self->worldPos));
                self->heading = ArctangentOfRatio(toAim.y, toAim.x);
                self->flamethrowerAim->target = self->targetTorch->aimPoint->parent;
                self->flamethrowerAim->point = self->targetTorch->aimPoint->pos;
                self->flameSpawner->settings->output.particles.endSource = self->targetTorch->flameEnd;
            }
        }
    } else {
        self->flamethrowerAim->target = self->aheadTarget;
        self->flamethrowerAim->point = g_zeroVector;
    }
    GetStateWalkerCurrentKey(self->stageWalker, &stageNow);
    if (stageNow == SWAMP_SKIFF_STAGE_PLAYING) {
        SpawnPiranhaAtRandomPoint(self);
    }
}

// Shows the count of torches, the fuel and the timer while playing, unless a menu or a fade covers
// the screen.
void ShowSwampSkiffDisplays(SwampSkiff* self)
{
    s32 stageKey;
    GetStateWalkerCurrentKey(self->stageWalker, &stageKey);
    s32 visible = 0;
    if (stageKey == SWAMP_SKIFF_STAGE_PLAYING) {
        visible = AreMenusAndFadeClear();
    }
    if (visible) {
        g_minigameCountCaption.vt->show(&g_minigameCountCaption);
        g_piranhaCountCaption.vt->show(&g_piranhaCountCaption);
        g_timerElement.vt->show(&g_timerElement);
    } else {
        g_minigameCountCaption.vt->hide(&g_minigameCountCaption);
        g_piranhaCountCaption.vt->hide(&g_piranhaCountCaption);
        g_timerElement.vt->hide(&g_timerElement);
    }
}

// Has the first piranha that is not out leap from a random free spawn point, once its time has come.
void SpawnPiranhaAtRandomPoint(SwampSkiff* self)
{
    ListFrame frame;
    if (g_gameClock.time < self->nextPiranhaSpawnTime) {
        return;
    }
    s32 i;
    for (i = 0; i < self->piranhaCount; i++) {
        if (!IsObjectAttached(self->piranhas[i])) {
            break;
        }
    }
    if (i >= self->piranhaCount) {
        self->nextPiranhaSpawnTime = F32_MAX;
        return;
    }
    Piranha* piranha = self->piranhas[i];
    s32 skip = RandomIntInRange(0, CountListItems(&self->freeSpawnPoints) - 1);
    SpawnPoint* point = (SpawnPoint*)self->freeSpawnPoints.head;
    for (s32 j = 0; j < skip; j++) {
        point = point->link.next;
    }
    if (!point) {
        return;
    }
    RemoveFromList(&self->freeSpawnPoints, point);
    AppendToList(&self->usedSpawnPoints, point);
    piranha->desc->addToParent(piranha);
    piranha->descriptor()->setPosition(piranha, &point->worldPos);
    piranha->descriptor()->setRotation(piranha, &point->worldRot);
    piranha->descriptor()->setVelocity(piranha, &g_zeroVector);
    piranha->descriptor()->setSpin(piranha, &g_zeroVector);
    ChangeAgentState(piranha, PIRANHA_STATE_ENTERING, NULL);
    piranha->spawnPoint = point;
    SetSpawnPointState(point, SPAWN_POINT_ACTIVE);
    self->nextPiranhaSpawnTime = g_gameClock.time + g_piranhaSpawnInterval;
}

// Frees the spawn point a piranha has leapt out of.
void ReleasePiranhaSpawnPoint(SwampSkiff* self, Piranha* piranha)
{
    SpawnPoint* point = piranha->spawnPoint;
    SetSpawnPointState(point, SPAWN_POINT_IDLE);
    RemoveFromList(&self->usedSpawnPoints, point);
    AppendToList(&self->freeSpawnPoints, point);
    piranha->spawnPoint = NULL;
}

void ComputeSwampSkiffContactMaterial(SwampSkiff* self, BodyContact* contact)
{
    contact->bounce = g_swampSkiffContactBounce;
    contact->friction = g_swampSkiffContactFriction;
}

// Floats the skiff on the water: pushes it up by how deep it lies, draws its velocity toward the
// water's flow and damps its spin, all scaled by the depth, more along the surface's normal; and
// throws up its wake.
// Bug: without drag flowVelocity is never set, and the wake's strength is computed from it.
void ApplySwampSkiffLiquidContact(SwampSkiff* self, LiquidVolume* liquid, f32 dt)
{
    Vec4 flowVelocity;
    Vec4 flowSpin;
    Vec4 force;
    Vec4 spinChange;
    Vec4 point;
    Vec4 normal;
    SpringGains gains;
    f32 depth = MeasureLiquidImmersion(liquid, (Character*)self, &point, &normal);
    if (liquid->model.oscillatedParts) {
        Vec4 offsets[3];    // two offsets along the surface, then the normal
        offsets[2] = normal;
        BuildPerpendicularPair(&offsets[2], offsets, &g_unitXVector, &g_unitZVector);
        ComputeOscillatorDisplacement(liquid->model.oscillatedParts->oscillator, MIN_WAVELENGTH_FELT, &point, offsets, NULL,
                                      offsets, NULL);
        Vu0::Set(normal, Vu0::NormalizeOr(Vu0::Cross(Vu0::Q(offsets[0]), Vu0::Q(offsets[1])), Vu0::Q(g_unitZVector)));
    }
    f32 buoyancy = self->buoyancyFactor * liquid->buoyancyFactor;
    f32 drag = self->dragFactor * liquid->dragFactor;
    if (buoyancy != 0.0f) {
        Vu0::Q(force) = Vu0::MulX(Vu0::Q(self->gravity), Vu0::Scalar(-buoyancy * depth));
        ConstrainColliderVector(self, &self->linearAnchor, &force, &force, NULL);
        AddColliderForce(self, &force);
    }
    if (drag != 0.0f) {
        Vec4 velAlong;
        Vec4 velAcross;
        Vec4 targetVelAlong;
        Vec4 targetVelAcross;
        Vec4 spinAlong;
        Vec4 spinAcross;
        Vec4 targetSpinAlong;
        Vec4 targetSpinAcross;
        s32 i;
        GetLiquidFlowAtPoint(liquid, &self->worldPos, &flowVelocity, &flowSpin);
        Vu0::Q(force) = Vu0::Sub(Vu0::Q(flowVelocity), Vu0::Q(self->velocity));
        SplitVectorAlongAxis(&force, &normal, &velAlong, &velAcross);
        f32 normalGain = g_swampSkiffContactNormalGainBias + depth;
        for (i = 0; i < 3; i++) {
            gains.gains[i] = g_swampSkiffContactVelocityGain.gains[i] * normalGain * drag;
        }
        Vu0::Q(targetVelAlong) = Vu0::Add(Vu0::Q(self->velocity), Vu0::Q(velAlong));
        SteerColliderTowardPosition(self, NULL, NULL, &targetVelAlong, gains.gains, dt);
        for (i = 0; i < 3; i++) {
            gains.gains[i] = g_swampSkiffContactVelocityGain.gains[i] * depth * drag;
        }
        Vu0::Q(targetVelAcross) = Vu0::Add(Vu0::Q(self->velocity), Vu0::Q(velAcross));
        SteerColliderTowardPosition(self, NULL, NULL, &targetVelAcross, gains.gains, dt);
        Vu0::Q(spinChange) = Vu0::Sub(Vu0::Q(g_zeroVector), Vu0::Q(self->spin));
        SplitVectorAlongAxis(&spinChange, &normal, &spinAlong, &spinAcross);
        for (i = 0; i < 3; i++) {
            gains.gains[i] = g_swampSkiffContactSpinGain.gains[i] * depth * drag;
        }
        Vu0::Q(targetSpinAlong) = Vu0::Add(Vu0::Q(self->spin), Vu0::Q(spinAlong));
        SteerColliderTowardRotation(self, NULL, NULL, &targetSpinAlong, gains.gains, dt);
        for (i = 0; i < 3; i++) {
            gains.gains[i] = g_swampSkiffContactSpinGain.gains[i] * drag;
        }
        Vu0::Q(targetSpinAcross) = Vu0::Add(Vu0::Q(self->spin), Vu0::Q(spinAcross));
        SteerColliderTowardRotation(self, NULL, NULL, &targetSpinAcross, gains.gains, dt);
    }
    if (depth > 0.0f && depth < 1.0f && normal.z > 0.9f) {
        SpawnLiquidSplashes(self, liquid, &flowVelocity, dt, &point, 0.1f,
                            ((self->boundsMax.x - self->boundsMin.x) + (self->boundsMax.y - self->boundsMin.y))
                                * 0.25f);
    } else {
        EndPlayingSound(self->splashSound, 0);
    }
}

void HandleSwampSkiffNotification(SwampSkiff* self, s32 kind, ObjectNotice* notice)
{
    s32 stageKey;
    HandleControllableNotification(self, kind, notice);
    switch (kind) {
    case OBJECT_NOTIFY_CONTACT_ENDED:
        self->liquid = NULL;
        break;
    case OBJECT_NOTIFY_CONTACT_BEGAN:
        self->liquid = (LiquidVolume*)notice->source;
        break;
    case OBJECT_NOTIFY_WALKER_EDGE_STARTED:
        if ((StateWalker*)notice != self->stageWalker) {
            break;
        }
        GetStateWalkerCurrentKey(self->stageWalker, &stageKey);
        switch (stageKey) {
        case SWAMP_SKIFF_STAGE_PLAYING:
            g_piranhaCountCaption.target = &self->fuelShots;
            g_minigameCountCaption.target = &self->litTorchCount;
            g_minigameCountCaption.limit = &self->torchCount;
            SetWorldHudOwner(self->world, self);
            ShowTimer(&g_timerElement, self->timeLimit);
            SetTimerLimit(&g_timerElement, 0.0f, EndSwampSkiffOnTimeout);
            StartTimerCounting(&g_timerElement);
            break;
        case SWAMP_SKIFF_STAGE_WON:
        case SWAMP_SKIFF_STAGE_TIMED_OUT:
            StopTimer(&g_timerElement);
            g_minigameCountCaption.vt->hide(&g_minigameCountCaption);
            g_piranhaCountCaption.vt->hide(&g_piranhaCountCaption);
            g_timerElement.vt->hide(&g_timerElement);
            SetWorldHudOwner(self->world, NULL);
            break;
        }
        break;
    }
}

void StartPiranha(Piranha* self)
{
    StartAgent(self);
}

// Steps a piranha: in the water, once its leap is over, it swims toward its heading velocity, the
// faster the less it has to turn; until then it moves as an agent does.
void StepPiranha(Piranha* self, f32 dt)
{
    if (self->liquid && self->leapLandTime <= g_gameClock.time) {
        Vec4 accel;
        Vec4 targetVel;
        ApplyCharacterSteering(self);
        Vu0::Q(targetVel) = Vu0::RotateVecRows(self->worldRot, Vu0::MulX(Vu0::Q(self->headingVelocity), Vu0::Scalar(-1.0f)));
        Vu0::Q(accel) = Vu0::DivX(Vu0::Sub(Vu0::Q(targetVel), Vu0::Q(self->velocity)), Vu0::Scalar(dt));
        f32 turn = fabsf(WrapAngle(self->heading - ArctangentOfRatio(self->worldRot.r[0].y, self->worldRot.r[0].x)));
        f32 accelScale = g_unitRange.Limit(g_piranhaAccelTurnCurve.Eval(turn));
        ClampVectorLength(&accel, &accel, g_piranhaMaxAcceleration * accelScale);
        AddColliderForce(self, &accel);
        if (!self->parent && !(self->colliderFlags & COLLIDER_FLAG_GRAVITY_OFF)) {
            Vec4 force;
            ConstrainColliderVector(self, &self->linearAnchor, &self->gravity, &force, NULL);
            AddColliderForce(self, &force);
        }
        for (ColliderAttachment* link = self->attached; link; link = link->next) {
            link->owner->descriptor()->stepAttached(link->owner, link, dt);
        }
    } else {
        StepAgent(self, dt);
    }
}

s32 ChoosePiranhaState(Piranha* self)
{
    s32 next;

    switch (self->state) {
    case AGENT_STATE_IDLE:
        if (GetAgentSquadState(self) == GUARD_SQUAD_STATE_CALM) {
            next = AGENT_STATE_RETURN;
        } else {
            next = ChooseAgentState(self);
        }
        break;
    case PIRANHA_STATE_ENTERING:
        next = PIRANHA_STATE_ENTERING;
        if (self->liquid) {
            next = AGENT_STATE_DECIDE;
        }
        break;
    default:
        next = ChooseAgentState(self);
        break;
    }
    return next;
}

// Sets where a piranha swims: straight away from the skiff where an agent would chase it, else from one random
// point of the lake to another.
void UpdatePiranhaGoal(Piranha* self, s32 onEntry)
{
    Vec4 step;
    Vec4 goal;
    Vec4 fleeDistance;
    switch (self->state) {
    case AGENT_STATE_CHASE:
    case AGENT_STATE_FACE_TARGET: {
        Controllable* skiff = GetActiveControllable();
        Vu0::Q(step) = Vu0::Sub(Vu0::Q(self->worldPos), Vu0::Q(skiff->worldPos));
        step.z = 0.0f;
        Vu0::Q(fleeDistance) = Vu0::FromFloat(800.0f);
        u128 away = Vu0::Q(step);
        Vu0::Q(step) = Vu0::MulX(Vu0::DivX(away, Vu0::Length(away)), Vu0::Q(fleeDistance));
        FitStepToPointGraph(self->pathGraph, 1.0f, &self->worldPos, &step);
        Vu0::Q(goal) = Vu0::Add(Vu0::Q(self->worldPos), Vu0::Q(step));
        SetAgentGoalPoint(self, &goal);
        break;
    }
    case AGENT_STATE_RETURN:
        if (onEntry == 0) {
            break;
        }
        s32 farEnough;
        do {
            PickRandomPointOnPointGraph(self->pathGraph, &step);
            u128 offset = Vu0::Sub(Vu0::Q(step), Vu0::Q(self->worldPos));
            farEnough = g_piranhaWanderMinDistance < Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(offset, offset)));
        } while (farEnough == 0);
        SetAgentGoalPoint(self, &step);
        break;
    case PIRANHA_STATE_ENTERING:
        if (onEntry == 0) {
            break;
        }
        SnapPointToPointGraphObject(self->pathGraph, &self->worldPos, &step);
        SetAgentGoalPoint(self, &step);
        break;
    default:
        UpdateAgentGoal(self, onEntry);
        break;
    }
}

void LeavePiranhaState(Piranha* self, s32 nextState)
{
    if (self->state == PIRANHA_STATE_ENTERING) {
        SwampSkiff* skiff = (SwampSkiff*)GetActiveControllable();
        ReleasePiranhaSpawnPoint(skiff, self);
        Vec4 velocity = self->velocity;
        velocity.z = 0.0f;
        self->descriptor()->setVelocity(self, &velocity);
    }
    LeaveAgentState(self, nextState);
}

void EnterPiranhaState(Piranha* self, s32 oldState, Animation* clip)
{
    EnterAgentState(self, oldState, clip);
    if (self->state == PIRANHA_STATE_ENTERING) {
        FaceAgentAlongPath(self);
    }
}

// A fleeing piranha swims faster the nearer the skiff is, and slower the higher the level's assist level.
void UpdatePiranhaState(Piranha* self)
{
    f32 curve[3];
    f32 range[2];
    UpdateAgentState(self);
    if (self->state != AGENT_STATE_CHASE) {
        return;
    }
    for (s32 i = 0; i < 3; i++) {
        curve[i] = g_currentLevel->assistLevel * g_piranhaAssistAnimSpeedCurve.c[i]
            + (1.0f - g_currentLevel->assistLevel) * g_piranhaAnimSpeedCurve.c[i];
    }
    for (s32 i = 0; i < 2; i++) {
        range[i] = g_currentLevel->assistLevel * g_piranhaAssistAnimSpeedRange[i]
            + (1.0f - g_currentLevel->assistLevel) * g_piranhaAnimSpeedRange[i];
    }
    u128 pos = Vu0::Q(self->worldPos);
    Controllable* skiff = GetActiveControllable();
    u128 offset = Vu0::Sub(pos, Vu0::Q(skiff->worldPos));
    f32 distance = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(offset, offset)));
    SetAnimationPlayerSpeed(self->statePlayer, EvaluateClampedQuadratic(curve, range, distance));
}

void HandlePiranhaNotification(Piranha* self, s32 kind, ObjectNotice* notice)
{
    HandleAgentNotification(self, kind, notice);
    switch (kind) {
    case OBJECT_NOTIFY_CONTACT_ENDED:
        if (notice->object == self) {
            self->liquid = NULL;
        }
        break;
    case OBJECT_NOTIFY_CONTACT_BEGAN:
        if (notice->object == self) {
            self->liquid = (LiquidVolume*)notice->source;
        }
        break;
    }
}

// A piranha inside the skiff's zone is run over: it takes the hit of a cane, and the skiff gains a shot of fuel.
void UpdatePiranha(Piranha* self, f32 dt)
{
    SwampSkiff* skiff = (SwampSkiff*)GetActiveControllable();

    if (IsObjectOfKind(skiff, CLASS_SWAMP_SKIFF) && skiff->runOverZone
        && IsObjectAttached(skiff->runOverZone)
        && IsPointInsideObjectShape(skiff->runOverZone, &self->worldPos)) {
        ObjectEvent ev;
        ev.source = self;
        ev.attackMask = ATTACK_KIND_CANE;
        ev.target = self;
        if (DeliverObjectEvent(&ev, 0, NULL)) {
            skiff->fuelShots = MinInt(skiff->fuelShots + 1, g_swampSkiffMaxFuelShots);
            if (skiff->nextPiranhaSpawnTime == F32_MAX) {
                skiff->nextPiranhaSpawnTime = g_gameClock.time + g_piranhaSpawnInterval;
            }
        }
    }
    UpdateAgent(self, dt);
}

s32 CanPiranhaAttackTarget(Piranha* self)
{
    return 0;
}

// Returns whether a piranha sees the skiff: it notices it within its sight distance and loses it only farther away.
s32 CanPiranhaSeeTarget(Piranha* self)
{
    Controllable* skiff = GetActiveControllable();
    if (!skiff || !IsObjectOfKind(skiff, CLASS_SWAMP_SKIFF)) {
        return 0;
    }
    u128 offset = Vu0::Sub(Vu0::Q(skiff->worldPos), Vu0::Q(self->worldPos));
    f32 distance = Vu0::ToFloat(Vu0::Sqrt(Vu0::DotXY(offset, offset)));
    if (self->skiffNear != 0) {
        if (g_piranhaLoseSightDistance < distance) {
            self->skiffNear = 0;
        }
    } else if (distance < g_piranhaSightDistance) {
        self->skiffNear = 1;
    }
    return self->skiffNear;
}

// Each torch counts itself for the skiff, which has to light them all.
void StartTikiTorch(TikiTorch* self)
{
    ResolveObjectLinks(self, ARRAY_COUNT(g_tikiTorchLinks), g_tikiTorchLinks);
    StartPlacedObject(self);
    SwampSkiff* skiff = (SwampSkiff*)FindFirstObjectOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_SWAMP_SKIFF, NULL);
    if (skiff) {
        skiff->torchCount++;
    }
}
