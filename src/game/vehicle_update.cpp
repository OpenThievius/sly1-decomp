// SPDX-License-Identifier: CC0-1.0
// The vehicle's update and the player's control of it, its contacts and collisions, its drawing, its screen elements, and
// its race: path, markers, mode and reset. Its set-up, its physics and the driving of one that follows a path by itself
// are in vehicle.cpp.
#include "common.h"
#include "class_id.h"
#include "mul_rotation.h"
#include "vu0.h"
#include "pad_record.h"
#include "chicken_hunt.h"
#include "vehicle.h"
#include "explosive.h"
#include "breakable.h"
#include "camera.h"
#include "path_curve_object.h"
#include "object_finder.h"
#include "state_graph.h"
#include "functions/agent.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/explosive.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/collider_span.h"
#include "functions/matrix.h"
#include "functions/transform_object.h"
#include "functions/pad_input.h"
#include "functions/vehicle.h"
#include "functions/vehicle_effects.h"
#include "functions/placed_object.h"
#include "functions/object_class.h"
#include "functions/game_progress.h"
#include "functions/placed_object_model.h"
#include "functions/script_builtins.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/breakable.h"
#include "point_object.h"
#include "functions/assist_controller.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "agent_state.h"
#include "state_walker.h"
#include "faded_transform.h"
#include "functions/sound_system.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/object_finder.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/movie_player.h"
#include "functions/screen_element_set.h"
#include "functions/character.h"
#include "functions/vehicle_update.h"
#include "functions/world_builtins.h"
#include "scalar_math.h"
#include "level_data_ids.h"
#include "sound_effect.h"
#include "sound_effect_id.h"

// What a vehicle does to a body it runs into: the velocity it gives it, in its own frame, the
// share of its own velocity it adds, and the spin per unit of that velocity. Then the speed above which
// a floor grips the vehicle fully (ComputeVehicleContactMaterial).
Vec4 g_vehiclePushVelocity = { 2000.0f, 0.0f, 2000.0f, 0.0f };
f32 g_vehiclePushVelocityShare = 0.5f;
f32 g_vehiclePushSpinScale = 0.002f;
f32 g_vehicleGripMinSpeed = 800.0f;
// Eases a wheel that has left the ground back to its rest position.
RampProfile g_wheelReturnRamp = { 2000.0f, 0.0f, 0.15f, 0.0f };

// Pushes each body the vehicle touches, once, and gives the contacts back to the world. A pushed
// vehicle notes the time, a pushed guard is hurt.
void PushVehicleContacts(Vehicle* self)
{
    Vec4 push;
    Vec4 spin;
    if (!self->ramContacts) {
        return;
    }
    for (BodyContact* contact = self->ramContacts; contact; contact = contact->next) {
        s32 otherEnd = contact->end[0].body == self;
        Collider* other = contact->end[otherEnd].body;
        s32 i;
        // Skip a body it has pushed already.
        for (i = 0; i < self->pushedCount; i++) {
            if (other == self->pushed[i]) {
                break;
            }
        }
        if (i < self->pushedCount) {
            continue;
        }
        // Push it forward and up from the vehicle, and spin it over in that direction.
        TransformDirectionBetweenFrames(self, NULL, &g_vehiclePushVelocity, &push);
        Vu0::Q(push) = Vu0::MulAddX(Vu0::Q(push), Vu0::Q(self->velocity),
                                    Vu0::LoadScalar(g_vehiclePushVelocityShare));
        Vu0::Set(spin, Vu0::MulX(Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(push)),
                                 Vu0::LoadScalar(g_vehiclePushSpinScale)));
        other->descriptor()->setVelocity(other, &push);
        other->descriptor()->setSpin(other, &spin);
        if ((u32)self->pushedCount < ARRAY_COUNT(self->pushed)) {
            self->pushed[self->pushedCount++] = other;
        }
        if (IsObjectOfKind(other, CLASS_VEHICLE)) {
            ((Vehicle*)other)->pushedTime = g_gameClock.time;
        } else if (IsObjectOfKind(other, CLASS_AGENT)) {
            ChangeAgentState((Agent*)other, AGENT_STATE_HURT, NULL);
        }
    }
    FreePooledContactChain(self->world, self->ramContacts);
    self->ramContacts = NULL;
}

// Updates the vehicle each frame: its speed and heading by its mode, then its sound, steering,
// wheels, markers and contacts.
void UpdateVehicle(Vehicle* self, f32 dt)
{
    s32 aheadCount = 0;
    UpdateControllable(self, dt);
    switch (self->mode) {
    case VEHICLE_MODE_IDLE:
        self->targetSpeed = 0;
        break;
    case VEHICLE_MODE_PATH:
        UpdateVehiclePace(self);
        ChooseVehicleSideOffset(self, &aheadCount);
        AimVehicleAlongPath(self);
        break;
    case VEHICLE_MODE_PAD:
        break;
    }
    UpdateVehicleSound(self, dt);
    SteerVehicle(self);
    EmitVehicleWheelParticles(self);
    UpdateVehicleMarkers(self, aheadCount);
    PushVehicleContacts(self);
    // Upright: its up axis within 60 degrees of the vertical.
    if (self->rot.r[2].z > 0.5f) {
        self->uprightTime = g_gameClock.time;
    }
    if (self->mode != VEHICLE_MODE_IDLE) {
        ResetRootRestFrames(self);
    }
}

// Controls the vehicle the player is in: its heading, and in VEHICLE_MODE_PAD its speed and
// what Square does; then the state of its contest, a race or a tally contest.
void ControlVehicle(Vehicle* self, PadRecord* pad, f32 dt)
{
    // The heading: toward the stick, or kept as it is; in VEHICLE_MODE_PATH the path sets it.
    if (self->mode != VEHICLE_MODE_PATH) {
        if (pad->stickMagnitude > 0.0f) {
            ComputeCameraRelativeStickHeading(g_camera, pad, CAMERA_RELATIVE_STICK_LEFT, &self->targetHeading);
        } else {
            self->targetHeading = ArctangentOfRatio(self->rot.r[0].y, self->rot.r[0].x);
        }
    }
    // Driven by the pad: the speed from the stick, cut in a tampered copy of the game, and Square for
    // the kind's action.
    if (self->mode == VEHICLE_MODE_PAD) {
        self->targetSpeed = self->maxSpeed * pad->stickMagnitude;
        if (g_movieChecksumFailed != 0) {
            self->targetSpeed *= 0.4f;
        }
        if ((pad->pressed & PAD_BUTTON_SQUARE) != 0) {
            ClearPadPressedBits(pad, PAD_BUTTON_SQUARE);
            switch (self->kind) {
            case VEHICLE_KIND_RACE:
                // A nitro, or a refusal sound with none left or too soon after the last.
                if (self->nitros > 0 && g_nitroCooldown < g_gameClock.time - self->nitroTime) {
                    UseNitro(self);
                    StartSoundEffect(SOUND_EFFECT_NITRO_BOOST, NULL, NULL, NULL, 0.0f, 0.0f, 2.0f, -0.25f, 0.0f, NULL, NULL);
                } else {
                    StartSoundEffect(SOUND_EFFECT_TOCK, NULL, NULL, NULL, SOUND_DEFAULT_FAR_RANGE, SOUND_DEFAULT_NEAR_RANGE,
                                     1.0f, 0.0f, 0.0f, NULL, NULL);
                }
                break;
            case VEHICLE_KIND_TALLY:
                // Its attack; it may push every body again.
                if (self->walkerGraph) {
                    SetStateWalkerTarget(self->walker, WALKER_KEY_ATTACK);
                    self->pushedCount = 0;
                }
                break;
            case VEHICLE_KIND_PLAIN:
                break;
            }
        }
    }
    HandleStepSequenceSkipButtons(self, pad);
    // A zone limits the speed.
    if (self->activeZone) {
        self->targetSpeed = MinF(self->activeZone->maxSpeed, self->targetSpeed);
    }
    switch (self->kind) {
    // A race: while it is on, the place from the vehicles ahead, changed at most twice a second.
    case VEHICLE_KIND_RACE: {
        StateGraph* graph = (StateGraph*)FindFirstObjectById(self->world, OBJECT_SEARCH_WORLD, RACE_GRAPH_ID, NULL);
        if (graph) {
            s32 key;
            GetStateWalkerDestinationKey((StateWalker*)graph->walkers.head, &key);
            switch (key) {
            case RACE_KEY_RACING:
            case RACE_KEY_RIVAL_FINISHED:
                if (g_gameClock.time - self->placeChangeTime > 0.5f && self->path) {
                    Vehicle* vehicles[16];
                    s32 vehicleCount = GatherObjectsOfClass(self->world, OBJECT_SEARCH_WORLD, CLASS_VEHICLE,
                                                            NULL, ARRAY_COUNT(vehicles), vehicles);
                    s32 place = 1;
                    for (s32 i = 0; i < vehicleCount; i++) {
                        if (self != vehicles[i] && IsVehicleAhead(vehicles[i], self)) {
                            place++;
                        }
                    }
                    if (place != self->place || vehicleCount != self->placeCount) {
                        self->place = place;
                        self->placeCount = vehicleCount;
                        self->placeChangeTime = g_gameClock.time;
                    }
                }
                break;
            }
        }
        break;
    }
    // A tally contest: won when the player's tally reaches the goal, lost when the others' does,
    // which raises the assist level.
    case VEHICLE_KIND_TALLY: {
        StateGraph* graph = (StateGraph*)FindFirstObjectById(self->world, OBJECT_SEARCH_WORLD, RACE_GRAPH_ID, NULL);
        if (graph) {
            StateWalker* walker = (StateWalker*)graph->walkers.head;
            s32 key;
            GetStateWalkerDestinationKey(walker, &key);
            if (key == RACE_KEY_RACING) {
                if (g_vanTallyCaption.ownCount >= g_vehicleTallyGoal) {
                    SetStateWalkerTarget(walker, RACE_KEY_WON);
                } else if (g_fireSlugTallyCaption.ownCount >= g_vehicleTallyGoal) {
                    SetStateWalkerTarget(walker, RACE_KEY_LOST);
                    RaiseAssistForFailure(&g_assistController, 1.0f);
                }
            }
        }
        break;
    }
    case VEHICLE_KIND_PLAIN:
        break;
    }
}

// Shows the captions of the vehicle's contest, while no menu or fade is up: the nitros, lap and
// place of a race that is on, or the two tallies.
void UpdateVehicleScreenElements(Vehicle* self)
{
    s32 showRace = 0;
    s32 showTally = 0;
    switch (self->kind) {
    case VEHICLE_KIND_RACE: {
        StateGraph* graph = (StateGraph*)FindFirstObjectById(self->world, OBJECT_SEARCH_WORLD, RACE_GRAPH_ID, NULL);
        if (graph) {
            s32 key;
            GetStateWalkerDestinationKey((StateWalker*)graph->walkers.head, &key);
            switch (key) {
            case RACE_KEY_RACING:
            case RACE_KEY_RIVAL_FINISHED:
                showRace = AreMenusAndFadeClear();
                break;
            }
        }
        break;
    }
    case VEHICLE_KIND_TALLY:
        showTally = AreMenusAndFadeClear();
        break;
    }
    if (showRace != 0) {
        g_nitroCountCaption.vt->show(&g_nitroCountCaption);
        g_raceLapCaption.vt->show(&g_raceLapCaption);
        g_racePlaceCaption.vt->show(&g_racePlaceCaption);
    } else {
        g_nitroCountCaption.vt->hide(&g_nitroCountCaption);
        g_raceLapCaption.vt->hide(&g_raceLapCaption);
        g_racePlaceCaption.vt->hide(&g_racePlaceCaption);
    }
    if (showTally != 0) {
        g_vanTallyCaption.vt->show(&g_vanTallyCaption);
        g_fireSlugTallyCaption.vt->show(&g_fireSlugTallyCaption);
    } else {
        g_vanTallyCaption.vt->hide(&g_vanTallyCaption);
        g_fireSlugTallyCaption.vt->hide(&g_fireSlugTallyCaption);
    }
}

// Releases the wheels' contacts: those stamped with an older number no longer count.
void ReleaseVehicleContacts(Vehicle* self)
{
    self->contactStamp++;
}

// Whether a lies below b along axis (their dot products with it).
static inline s32 IsLowerAlong(const Vec4& a, const Vec4& b, const Vec4& axis)
{
    return Vu0::ToFloat(Vu0::Dot(Vu0::Q(a), Vu0::Q(axis))) < Vu0::ToFloat(Vu0::Dot(Vu0::Q(b), Vu0::Q(axis)));
}

// Wheels 0 and 1 are the front pair, 2 and 3 the rear.
static inline s32 IsFrontWheel(s32 wheel)
{
    return wheel < 2;
}

// A wheel's radius: the front and the rear pair have their own.
static inline f32 WheelRadius(Vehicle* self, s32 frontPair)
{
    return frontPair ? self->frontWheelRadius : self->rearWheelRadius;
}

// Collides the vehicle with another collider. On ground, each wheel sweeps a segment down its
// suspension, from its start point to its rest position at the bottom of the wheel, and keeps its
// lowest hit of the frame. Anything else meets the vehicle's contact mesh.
void CollideVehicleWithObject(Vehicle* self, Collider* other, s32 faceCount, FaceTreeNode* faceList,
                                   FaceTreeNode* cursor)
{
    if ((other->colliderFlags & COLLIDER_FLAG_TREE_LOCKED) != 0
        || (other->desc->flags & CLASS_FLAG_STRIKE_BREAKABLE) != 0) {
        for (u32 i = 0; i < VEHICLE_WHEEL_COUNT; i++) {
            VehicleWheel* wheel = &self->wheels[i];
            s32 frontPair = IsFrontWheel(i);
            Vec4 from;
            Vec4 to;
            Vec4 radiusSplat;
            ColliderSpan hit;
            from = wheel->strutTop->pos;
            from.z -= (frontPair ? self->frontWheelRadius : self->rearWheelRadius);
            TransformPointBetweenFrames(self, NULL, &from, &from);
            to = wheel->part->initialPos;
            to.z -= (frontPair ? self->frontWheelRadius : self->rearWheelRadius);
            TransformPointBetweenFrames(self, NULL, &to, &to);
            // Draw the start back, away from the end, by the radius.
            u128* fromQuad = &Vu0::Q(from);
            u128 start = *fromQuad;
            f32 radius = WheelRadius(self, frontPair);
            u128 back = Vu0::Sub(Vu0::Q(from), Vu0::Q(to));
            Vu0::Q(radiusSplat) = Vu0::FromFloat(radius);
            *fromQuad = Vu0::MulAddX(start, Vu0::Normalize(back), Vu0::Q(radiusSplat));
            if (CollectColliderSpansInCut(other, cursor, &from, &to, 1, &hit) > 0 && hit.time[0] > 0.0f) {
                // Keep the wheel's lowest contact of this frame, with the ground's motion there.
                if (wheel->contactStamp != self->contactStamp + 1
                    || IsLowerAlong(wheel->contactPoint, hit.point[0], self->rot.r[2])) {
                    wheel->contactStamp = self->contactStamp + 1;
                    wheel->contactPoint = hit.point[0];
                    wheel->contactNormal = hit.normal[0];
                    ComputeObjectMotionInFrame(other, NULL, &wheel->contactPoint, &wheel->groundVelocity, NULL,
                                               NULL, NULL);
                }
                // Driving over an explosive sets it off; a contact breakable that accepts the
                // vehicle takes its weight and breaks.
                if (other->id != OBJECT_ID_LEVEL) {
                    if ((other->desc->flags & CLASS_FLAG_EXPLOSIVE) != 0) {
                        if (((Explosive*)other)->contactMode == EXPLOSIVE_CONTACT_ANY) {
                            StartExplosiveCountdown((Explosive*)other, 0.0f);
                        }
                    } else if (IsObjectOfKind(other, CLASS_CONTACT_BREAKABLE)
                        && ((ContactBreakable*)other)->breakPending == 0 && CanObjectBreak((Breakable*)other, self)) {
                        ContactBreakable* breakable = (ContactBreakable*)other;
                        if (breakable->linearAnchorPreset != -1) {
                            SetColliderLinearAnchorPreset(other, breakable->linearAnchorPreset);
                        }
                        if (breakable->angularAnchorPreset != -1) {
                            SetColliderAngularAnchorPreset(other, breakable->angularAnchorPreset);
                        }
                        breakable->breakPending = 1;
                        breakable->toucher = self;
                        breakable->mass *= breakable->touchedMassScale;
                    }
                }
            }
        }
    // Anything else meets the vehicle's contact mesh: a sphere against it, or mesh against mesh.
    } else if (self->bumper && IsObjectAttached(self->bumper)) {
        if ((other->colliderFlags & COLLIDER_FLAG_SPHERE) != 0) {
            Collider* mesh = self->bumper;
            AddSphereMeshContacts(other, other->sphereRadius, &other->worldPos, mesh, mesh->tree.count,
                            mesh->tree.nodes, NULL, &self->ramContacts);
        } else if (faceList) {
            AddMeshMeshContacts(self->bumper, other, faceCount, faceList, cursor, &self->ramContacts);
        }
    }
}

// Sets the friction and bounce of one of the vehicle's contacts. Against something locked in place
// it slides, but a floor (its normal within 45 degrees of up) grips fully while it moves fast.
void ComputeVehicleContactMaterial(Vehicle* self, BodyContact* contact, s32 end)
{
    if ((contact->end[1 - end].body->colliderFlags & COLLIDER_FLAG_LOCKED_TO_BODY) == 0) {
        contact->friction = 0.15f;
        contact->bounce = 0.5f;
    } else if (contact->normal.z * g_contactSideSigns[end] > FLOOR_MIN_NORMAL_Z
               && Vu0::ToFloat(Vu0::Length(Vu0::Vec::Of(self->velocity))) > g_vehicleGripMinSpeed) {
        contact->friction = 1.0f;
        contact->bounce = 0.15f;
    } else {
        contact->friction = contact->bounce = 0.0f;
    }
}

// Updates the model's bones, then places the wheels: each on the ground it touches, or eased back to
// its rest position, turned by its roll and, in front, by the steering.
void UpdateVehicleBoneMatrices(Vehicle* self, FadedTransform* transform)
{
    UpdateModelBoneMatrices(self, transform);
    for (u32 i = 0; i < VEHICLE_WHEEL_COUNT; i++) {
        VehicleWheel* wheel = &self->wheels[i];
        Mat3 world;
        Mat3 tilt;
        Mat3 turn;
        wheel->turnAngle += wheel->turnRate * g_gameClock.dt;
        if (wheel->contactStamp == self->contactStamp) {
            TransformPointBetweenFrames(NULL, self, &wheel->contactPoint, &wheel->placedPos);
            wheel->placedPos.z += (IsFrontWheel(i) ? self->frontWheelRadius : self->rearWheelRadius);
        } else {
            Vu0::Q(wheel->placedPos) = ApproachPointWithRamp(Vu0::Q(wheel->placedPos),
                                                             Vu0::Q(wheel->part->initialPos), g_gameClock.dt,
                                                             &g_wheelReturnRamp.ramp, NULL);
        }
        if (IsFrontWheel(i)) {
            BuildAxisAngleMatrix(&g_unitZVector, self->steerAngle, &tilt);
        } else {
            tilt = g_identityMatrix;
        }
        BuildAxisAngleMatrix(&g_unitYVector, wheel->turnAngle, &turn);
        world = MulRotation(tilt, turn);
        if (wheel->suspensionBone) {
            Vec4 moved;
            TransformPointBetweenFrames(wheel->part->parent, wheel->suspensionBone->parent, &wheel->placedPos, &moved);
            wheel->suspensionBone->descriptor()->setPosition(wheel->suspensionBone, &moved);
        }
        wheel->part->descriptor()->setPosition(wheel->part, &wheel->placedPos);
        wheel->part->descriptor()->setRotation(wheel->part, &world);
    }
}

// Draws the vehicle, then its shadow, kept upright, and the axles as beams between its front and its
// rear wheels.
void DrawVehicle(Vehicle* self, Camera* camera, FadedTransform* transform)
{
    DrawCollider(self, camera, transform);
    // The shadow: upright, stretched as the vehicle is.
    if (self->shadow) {
        f32 axisLength[3];
        FadedTransform shadowTransform;
        Vec4 pos;
        Mat3 rot;
        for (s32 i = 0; i < 3; i++) {
            Vu0::StoreX(axisLength[i], Vu0::Length(Vu0::Q(self->worldRot.r[i])));
        }
        BuildPlacedObjectTransform(self, transform, &shadowTransform);
        RotateMatrixUpright(&self->worldRot, NULL, &rot);
        f32 scaleX = MaxF(axisLength[2], axisLength[0]);
        f32 scaleY = MaxF(axisLength[2], axisLength[1]);
        Vu0::Q(rot.r[0]) = Vu0::MulX(Vu0::Q(rot.r[0]), Vu0::Scalar(scaleX));
        Vu0::Q(rot.r[1]) = Vu0::MulX(Vu0::Q(rot.r[1]), Vu0::Scalar(scaleY));
        Vu0::Q(pos) = Vu0::Add(Vu0::Q(self->worldPos), Vu0::Rotate(rot, Vu0::Q(self->shadow->pos)));
        BuildMatrixFromRotationAndTranslation(&pos, &rot, &shadowTransform.matrix);
        self->shadow->descriptor()->queueModelParts(self->shadow, camera, &shadowTransform);
    }
    if (self->frontAxle || self->rearAxle) {
        Vec4 wheelPoints[VEHICLE_WHEEL_COUNT];
        for (s32 i = 0; i < VEHICLE_WHEEL_COUNT; i++) {
            TransformPointBetweenFrames(self, NULL, &self->wheels[i].placedPos, &wheelPoints[i]);
        }
        if (self->frontAxle) {
            DrawBeamBetweenPoints(self->frontAxle, camera, &wheelPoints[0], &wheelPoints[1], 1.0f,
                                  transform ? transform->outerFade : 1.0f);
        }
        if (self->rearAxle) {
            DrawBeamBetweenPoints(self->rearAxle, camera, &wheelPoints[2], &wheelPoints[3], 1.0f,
                                  transform ? transform->outerFade : 1.0f);
        }
    }
}

// Grows the collider's bounds to hold the wheels at their rest positions.
void UpdateVehicleBounds(Vehicle* self)
{
    UpdateColliderBounds(self);
    for (u32 i = 0; i < VEHICLE_WHEEL_COUNT; i++) {
        VehicleWheel* wheel = &self->wheels[i];
        if (wheel->part) {
            Vec4 center = wheel->part->initialPos;
            TransformPointBetweenFrames(self, NULL, &center, &center);
            ExpandColliderBoundsBySphere(self, &center, WheelRadius(self, IsFrontWheel(i)));
        }
    }
}

// Starts a key scene; the partner, the driver, plays it in the vehicle's place when it has one.
void StartVehicleKeyScene(Vehicle* self, s32 mode, PlacedObject* other)
{
    if (self->partner) {
        SetAgentPatrolClip(self->partner, NULL);
        self->partner->descriptor()->startKeyScene(self->partner, mode, other);
    } else {
        StartControllableKeyScene(self, mode, other);
    }
}

// Finds where the vehicle is on its path: the nearest path time, the distance along the path there
// and how far to the side of it the vehicle is.
void LocateVehicleOnPath(Vehicle* self)
{
    if (self->path) {
        Vec4 nearest;
        Vec4 tangent;
        Vec4 side;
        PathCurve* curve = self->path->curve;
        if (curve->vt->findNearestNearTime) {
            curve->vt->findNearestNearTime(curve, &self->pos, self->pathTime, NULL, &nearest, &tangent,
                                           &self->pathTime, NULL);
        }
        Vu0::Q(side) = Vu0::Normalize(Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(tangent)));
        self->pathDistance = self->path->curve->vt->lengthAtTime(self->path->curve, self->pathTime);
        Vu0::StoreX(self->sideOffset, Vu0::Dot(Vu0::Sub(Vu0::Q(self->pos), Vu0::Q(nearest)), Vu0::Q(side)));
    }
}

// Recomputes the collider's frame, then the vehicle's position on its path.
void RecomputeVehicleFrame(Vehicle* self)
{
    RecomputeColliderFrame(self);
    LocateVehicleOnPath(self);
}

// Captures the collider's pose, as the base collider does.
void CaptureVehiclePose(Vehicle* self, f32 dt, ColliderPose* pose)
{
    CaptureColliderPose(self, dt, pose);
}

// The player gets into the vehicle or leaves it: the race captions then show its nitros, lap and
// place; left while driven by the pad, it goes idle.
void HandleVehicleActivation(Vehicle* self, s32 active)
{
    HandleControllableActivation(self, active);
    if (active) {
        g_nitroCountCaption.target = &self->nitros;
        g_raceLapCaption.target = &self->lap;
        g_raceLapCaption.limit = &self->lapCount;
        g_racePlaceCaption.target = &self->place;
        g_racePlaceCaption.limit = &self->placeCount;
        SetWorldHudOwner(self->world, self);
    } else if (self->mode == VEHICLE_MODE_PAD) {
        SetVehicleMode(self, VEHICLE_MODE_IDLE);
    }
}

// A tally collider that breaks scores for the first tally when this vehicle broke it, else for the
// second, until either reaches the goal.
void HandleVehicleNotification(Vehicle* self, s32 kind, void* arg)
{
    HandleControllableNotification(self, kind, arg);
    if (kind == OBJECT_NOTIFY_BROKEN && ((ContactBreakable*)arg)->id == VEHICLE_TALLY_COLLIDER_ID) {
        if (g_vanTallyCaption.ownCount < g_vehicleTallyGoal && g_fireSlugTallyCaption.ownCount < g_vehicleTallyGoal) {
            if (((ContactBreakable*)arg)->toucher->root == self) {
                g_vanTallyCaption.ownCount++;
            } else {
                g_fireSlugTallyCaption.ownCount++;
            }
        }
    }
}

// Gives the vehicle a path, and finds its own place and that of every lap marker on it.
void SetVehiclePath(Vehicle* self, PathCurveObject* path)
{
    self->path = path;
    PathCurve* curve = path->curve;
    if (curve->vt->findNearestPoint) {
        curve->vt->findNearestPoint(curve, &self->pos, NULL, NULL, NULL, &self->pathTime, NULL);
    }
    LocateVehicleOnPath(self);
    self->sideTarget = self->sideOffset;
    self->pathLength = self->path->curve->vt->endLength(self->path->curve);
    for (s32 i = 0; i < self->markerCount; i++) {
        PathMarker* marker = &self->markers[i];
        if (marker->kind == PATH_MARKER_KIND_LAP) {
            Vec4 markerPos;
            GetObjectWorldPosition(marker->item, &markerPos);
            PathCurve* pathCurve = self->path->curve;
            if (pathCurve->vt->findNearestPoint) {
                pathCurve->vt->findNearestPoint(pathCurve, &markerPos, NULL, NULL, NULL, NULL, &marker->pathLength);
            }
        }
    }
}

// Gives the vehicle its racing line, and finds its place on it.
void SetVehicleRacingLine(Vehicle* self, PathCurveObject* path)
{
    self->racingLine = path;
    PathCurve* curve = path->curve;
    if (curve->vt->findNearestPoint) {
        Vec4 nearest;
        curve->vt->findNearestPoint(curve, &self->pos, NULL, &nearest, NULL, &self->racingLineTime, NULL);
    }
}

// Adds an object as a lap marker, in the ring of markers the vehicle passes in order.
void AddVehicleLapMarker(Vehicle* self, PlacedObject* item)
{
    if (!item || (u32)self->markerCount >= VEHICLE_MARKER_CAPACITY) {
        return;
    }
    PathMarker* marker = &self->markers[self->markerCount];
    self->markerCount++;
    marker->item = item;
    marker->kind = PATH_MARKER_KIND_LAP;
    // Link it into the ring after the first marker.
    if (!self->firstMarker) {
        self->currentMarker = marker;
        self->firstMarker = marker;
        marker->next = marker;
    } else {
        marker->next = self->firstMarker->next;
        self->firstMarker->next = marker;
        marker->index = marker->next->index + 1;
    }
    // Its distance along the path.
    if (self->path) {
        Vec4 markerPos;
        GetObjectWorldPosition(item, &markerPos);
        PathCurve* curve = self->path->curve;
        if (curve->vt->findNearestPoint) {
            curve->vt->findNearestPoint(curve, &markerPos, NULL, NULL, NULL, NULL, &marker->pathLength);
        }
    }
}

// Adds a zone to the vehicle's markers: ground with its own grip, top speed and wheel particles.
void AddVehicleZoneMarker(Vehicle* self, PlacedObject* item, f32 grip, f32 maxSpeed, BaseObject* spinEmitter,
                          BaseObject* skidEmitter)
{
    if (item && (u32)self->markerCount < VEHICLE_MARKER_CAPACITY) {
        PathMarker* marker = &self->markers[self->markerCount];
        self->markerCount++;
        marker->item = item;
        marker->kind = PATH_MARKER_KIND_ZONE;
        marker->grip = grip;
        marker->maxSpeed = maxSpeed;
        marker->spinEmitter = spinEmitter;
        marker->skidEmitter = skidEmitter;
    }
}

// Changes the vehicle's mode; VEHICLE_MODE_PAD also puts the player in it.
void SetVehicleMode(Vehicle* self, s32 mode)
{
    if (mode != self->mode) {
        self->mode = mode;
        self->modeStartTime = g_gameClock.time;
        if (mode == VEHICLE_MODE_PAD && self != GetActiveControllable()) {
            ActivateControllable(self);
        }
    }
}

// A float in x of a quadword, by value.
static inline Quadword MakeFloatQuadword(f32 value)
{
    Quadword result;
    StoreFloatAsQuadword((u128*)&result, value);
    return result;
}

// The quadword at source, by value.
static inline Quadword LoadQuadword(void* source)
{
    Quadword result;
    CopyQuadword((u128*)&result, source);
    return result;
}

// Stores the sum of two vectors, each times its weight, in dst.
static inline void StoreWeightedSum(void* dst, f32 firstWeight, void* first, f32 secondWeight, void* second)
{
    StoreQuadword((u128*)dst, AddWeightedVectors(MakeFloatQuadword(firstWeight), LoadQuadword(first),
                                                 MakeFloatQuadword(secondWeight), LoadQuadword(second)));
}

// Puts the vehicle back at the start of the race, with its pace for the level's assist level.
void ResetVehicle(Vehicle* self)
{
    self->lap = 1;
    self->currentMarker = self->firstMarker;
    self->nitros = 0;
    self->nitroTime = -10.0f;
    self->paceChangeTime = -10.0f;
    self->pushedTime = -10.0f;
    self->placeChangeTime = -10.0f;
    // The race's pace: the hard and the easy one blended by the level's assist level.
    f32 easyWeight = g_unitRange.Limit(self->assistCurve.Eval(g_currentLevel->assistLevel));
    f32 hardWeight = 1.0f - easyWeight;
    StoreWeightedSum(&self->racePace.curve, hardWeight, &self->hardPace.curve, easyWeight, &self->easyPace.curve);
    self->racePace.range.Blend(hardWeight, self->hardPace.range, easyWeight, self->easyPace.range);
    f32 pace = self->racePace.range.Limit(self->racePace.curve.c[0]);
    self->paceTarget = pace;
    self->pace = pace;
}

// The sum of two vectors, each scaled by the x of its weight.
Quadword AddWeightedVectors(Quadword firstWeight, Quadword first, Quadword secondWeight, Quadword second)
{
    return Vu0::MulXSum(first, firstWeight, second, secondWeight);
}
