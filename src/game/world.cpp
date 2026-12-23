// SPDX-License-Identifier: CC0-1.0
// The rest of the vehicle (vehicle.cpp has its start), then the world: its set-up and
// teardown, its load from the level file, its queued calls and records, the searches of its
// colliders, and the built-ins scripts call on it.
#include "common.h"
#include "unaligned_word.h"
#include "sound_volume_channel.h"
#include "class_id.h"
#include "game_clock.h"
#include "button_code.h"
#include "mul_rotation.h"
#include "vu0.h"
#include "pad_record.h"
#include "sound_level.h"
#include "list_iter.h"
#include "controllable.h"
#include "explosive.h"
#include "breakable.h"
#include "screen_element.h"
#include "pause_menu_page.h"
#include "shapes.h"
#include "camera.h"
#include "step_sequence.h"
#include "world.h"
#include "queued_call.h"
#include "game_progress.h"
#include "buffered_stream.h"
#include "value_range.h"
#include "script_value.h"
#include "light.h"
#include "delayed_effect_burst.h"
#include "object_group.h"
#include "bee.h"
#include "rat.h"
#include "dart.h"
#include "path_curve_object.h"
#include "pickup.h"
#include "scope_marker.h"
#include "object_finder.h"
#include "state_graph.h"
#include "functions/agent.h"
#include "functions/material.h"
#include "functions/base_object.h"
#include "functions/camera.h"
#include "functions/explosive.h"
#include "functions/aim_spot.h"
#include "functions/collider.h"
#include "functions/collider_contact.h"
#include "functions/collider_span.h"
#include "functions/display.h"
#include "functions/heap.h"
#include "functions/iop_commands.h"
#include "functions/matrix.h"
#include "functions/object_properties.h"
#include "functions/oscillator.h"
#include "functions/pad_input.h"
#include "functions/vehicle.h"
#include "functions/vehicle_effects.h"
#include "functions/placed_object.h"
#include "functions/placed_object_model.h"
#include "functions/player_air.h"
#include "functions/climbable.h"
#include "functions/pose_source.h"
#include "functions/screen_element.h"
#include "functions/pickup.h"
#include "functions/script_builtins.h"
#include "functions/script_machine.h"
#include "functions/state_walker.h"
#include "functions/controllable.h"
#include "functions/sneak_targets.h"
#include "functions/world_contacts.h"
#include "functions/switch.h"
#include "point_object.h"
#include "functions/curve_segment.h"
#include "functions/buffered_stream.h"
#include "functions/game_progress.h"
#include "functions/assist_controller.h"
#include "functions/object_list.h"
#include "functions/element_stack.h"
#include "functions/math_helpers.h"
#include "quadratic_curve.h"
#include "vehicle_race.h"
#include "agent_state.h"
#include "pose_source.h"
#include "playing_sound.h"
#include "texture_projector.h"
#include "security_device.h"
#include "oscillator.h"
#include "particle_system.h"
#include "state_walker.h"
#include "disc_file_key.h"
#include "faded_transform.h"
#include "list_walk.h"
#include "scaled_quadword.h"
#include "functions/sound_system.h"
#include "functions/pause_menu.h"
#include "functions/arctangent_of_ratio.h"
#include "functions/raccoon_logo.h"
#include "functions/sprint_commentary.h"
#include "functions/effect_spawner.h"
#include "functions/game_clock.h"
#include "functions/global_tables.h"
#include "functions/draw_requests.h"
#include "functions/main_loop.h"
#include "functions/memory_set.h"
#include "functions/movie_player.h"
#include "functions/player.h"
#include "functions/render_frame.h"
#include "functions/screen_element_set.h"
#include "functions/step_sequence.h"
#include "functions/character.h"
#include "functions/script_value.h"
#include "functions/world.h"
#include "scalar_math.h"
#include "level_data_ids.h"
#include "particle_chunk.h"
#include "screen_flash.h"

struct RaccoonLogo;

// The curve DrawProjectedCurve draws, as the points it draws lines between.
#define PROJECTED_CURVE_SAMPLES 10
struct SampledCurve {
    Vec4 points[PROJECTED_CURVE_SAMPLES];
    Rgba color;
};

// DrawProjectedLine's line: its ends in world space, then in clip space.
struct ProjectedLine {
    Vec4 world[2];
    Vec4 clip[2];
    Rgba color;
};

// How many copies FillPickupDropPool makes of the first object of a class.
struct ClassCopyCount {
    s32 classId;
    s32 count;
};

// The vehicle's sounds.
#define SOUND_NITRO_BOOST 0x5A              // a nitro is spent
#define SOUND_NITRO_REFUSED 0x73            // Square with no nitro, or too soon after the last

// The bodies a world holds before IsWorldBodyLimitReached refuses colliders.
#define WORLD_BODY_LIMIT 247

// The helpers LoadWorld creates for the effects: owners for the effects that need one of their own,
// and particle systems.
#define POOLED_EFFECT_OWNER_COUNT 10
#define POOLED_PARTICLE_SYSTEM_COUNT 40

// The four World::allowedVaultRewards bits above VAULT_REWARD_CLUE_BOTTLE_MAGNET, which no reward
// uses; a new world allows them too.
#define VAULT_REWARD_SPARE_BITS 0x3C0000

// What a vehicle does to a body it runs into: the velocity it gives it, in its own frame, the
// share of its own velocity it adds, and the spin per unit of that velocity. Then the speed above which
// a floor grips the vehicle fully (ComputeVehicleContactMaterial).
Vec4 g_vehiclePushVelocity = { 2000.0f, 0.0f, 2000.0f, 0.0f };
f32 g_vehiclePushVelocityShare = 0.5f;
f32 g_vehiclePushSpinScale = 0.002f;
f32 g_vehicleGripMinSpeed = 800.0f;
// Eases a wheel that has left the ground back to its rest position.
RampProfile g_wheelReturnRamp = { 2000.0f, 0.0f, 0.15f, 0.0f };
#ifdef VERSION_EU
// The game's text in the language of the loaded world, a wide string per entry (LoadTextTable).
u16** g_textTableEntries = NULL;
#endif
// The lights of a level that has none of its own (CreateDefaultLights): the kinds to make one of,
// and their settings.
#define LIGHT_KIND_BIT(kind) (1 << (kind))
s32 g_defaultLightKinds = LIGHT_KIND_BIT(LIGHT_KIND_DIRECTIONAL);
Vec4 g_defaultLightColor = { 0.0f, 255.0f, 255.0f, 0.0f };
f32 g_defaultLightBrightAngle = 0;
f32 g_defaultLightMidLevel = 255.0f;
f32 g_defaultLightMidAngle = 240.0f;
f32 g_defaultLightDarkLevel = 0;
f32 g_defaultLightDarkAngle = 180.0f;
Vec4 g_defaultLightDirection = { -0.2f, 0.3f, -1.0f, 0.0f };
Vec4 g_defaultLightPosition = { 100.0f, -150.0f, 500.0f, 0.0f };
LightFalloff g_defaultPointLightRange = { 500.0f, 2500.0f };
LightFalloff g_defaultSquareSpotLightRange = { 500.0f, 2500.0f };
LightFalloff g_defaultRoundSpotLightRange = { 500.0f, 2500.0f };
#ifdef VERSION_EU
// The key GetWorldVoiceKey returns for an id past the loaded ones.
DiscFileKey g_emptyVoiceKey = { 0 };
#endif
// The six planes of the clip volume, which ClipSegmentToPlanes keeps a segment inside of.
Vec4 g_clipVolumePlanes[] = {
    { 1.0f, 0.0f, 0.0f, 1.0f }, { -1.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 1.0f },
    { 0.0f, -1.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, -1.0f, 1.0f }
};
World* g_currentWorld = NULL;
// Whether the level's scripts were written with their debug strings, which the loaders then skip.
u32 g_scriptStreamHasDebugInfo = 0;
// The level's image data and its header (ReadLevelFileHeader, ReadLevelImageData).
u8* g_levelImageData = NULL;
#ifdef VERSION_EU
// The number of entries of g_textTableEntries.
s32 g_textTableCount = 0;
#endif
s32 g_levelImageDataWanted = 0;
s32 g_levelImageDataSize = 0;
s32 g_levelImageDataKey = 0;
s32 g_levelImageTailBytes = 0;
#ifdef VERSION_EU
// The disc file keys of the level's voices, which LoadWorld reads (GetWorldVoiceKey).
#define WORLD_VOICE_KEY_COUNT 14
DiscFileKey* g_worldVoiceKeys[WORLD_VOICE_KEY_COUNT] = { NULL };
#endif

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
        self->uprightTime = g_gameTime;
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
                if (self->nitros > 0 && g_nitroCooldown < g_gameTime - self->nitroTime) {
                    UseNitro(self);
                    StartSoundEffect(SOUND_NITRO_BOOST, NULL, NULL, NULL, 0.0f, 0.0f, 2.0f, -0.25f, 0.0f, NULL, NULL);
                } else {
                    StartSoundEffect(SOUND_NITRO_REFUSED, NULL, NULL, NULL, 3000.0f, 300.0f, 1.0f, 0.0f, 0.0f,
                                     NULL, NULL);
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
            if (key <= RACE_KEY_RIVAL_FINISHED) {
                if (key >= RACE_KEY_RACING && g_gameClock.time - self->placeChangeTime > 0.5f && self->path) {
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
            if (key <= RACE_KEY_RIVAL_FINISHED) {
                if (key >= RACE_KEY_RACING) {
                    showRace = AreMenusAndFadeClear();
                }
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

// A wheel's radius: the front pair (wheels 0, 1) and the rear pair (2, 3) have their own.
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
            s32 frontPair = (s32)i < 2;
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
            *fromQuad = Vu0::MulAddX(start, Vu0::DivX(back, Vu0::Sqrt(Vu0::Dot(back, back))), Vu0::Q(radiusSplat));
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
                        f32 mass = other->mass;
                        breakable->breakPending = 1;
                        breakable->toucher = self;
                        other->mass = mass * breakable->touchedMassScale;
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
    } else {
        if (contact->normal.z * g_contactSideSigns[end] > 0.7f) {
            s32 fast = Vu0::ToFloat(Vu0::Length(Vu0::Q(self->velocity))) > g_vehicleGripMinSpeed;
            if (fast) {
                contact->friction = 1.0f;
                contact->bounce = 0.15f;
                return;
            }
        }
        contact->friction = contact->bounce = 0.0f;
    }
}

// Updates the model's bones, then places the wheels: each on the ground it touches, or eased back to
// its rest position, turned by its roll and, in front, by the steering.
void UpdateVehicleBoneMatrices(Vehicle* self, ParentFrame* frame)
{
    UpdateModelBoneMatrices(self, frame);
    for (u32 i = 0; i < VEHICLE_WHEEL_COUNT; i++) {
        VehicleWheel* wheel = &self->wheels[i];
        Mat3 world;
        Mat3 tilt;
        Mat3 turn;
        wheel->turnAngle += wheel->turnRate * g_gameClock.dt;
        if (wheel->contactStamp == self->contactStamp) {
            TransformPointBetweenFrames(NULL, self, &wheel->contactPoint, &wheel->placedPos);
            wheel->placedPos.z += (((s32)i < 2) ? self->frontWheelRadius : self->rearWheelRadius);
        } else {
            Vu0::Q(wheel->placedPos) = ApproachPointWithRamp(Vu0::Q(wheel->placedPos),
                                                             Vu0::Q(wheel->part->initialPos), g_gameClock.dt,
                                                             &g_wheelReturnRamp.ramp, NULL);
        }
        if ((s32)i < 2) {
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
            ExpandColliderBoundsBySphere(self, &center, WheelRadius(self, (s32)i < 2));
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
        u128 crossed = Vu0::Cross(Vu0::Q(g_unitZVector), Vu0::Q(tangent));
        Vu0::Q(side) = Vu0::DivX(crossed, Vu0::Length(crossed));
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
    if (!item) {
        return;
    }
    s32 index = self->markerCount;
    if ((u32)index >= VEHICLE_MARKER_CAPACITY) {
        return;
    }
    self->markerCount = index + 1;
    PathMarker* marker = &self->markers[index];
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

// The sum of two vectors, each times its weight, into dst.
static inline void StoreWeightedSum(void* dst, f32 firstWeight, void* first, f32 secondWeight, void* second)
{
    Quadword firstWeightQuad, firstQuad, secondWeightQuad, secondQuad;
    Quadword firstWeightArg, firstArg, secondWeightArg, secondArg;
    StoreFloatAsQuadword((u128*)&firstWeightQuad, firstWeight);
    firstWeightArg = firstWeightQuad;
    CopyQuadword((u128*)&firstQuad, first);
    firstArg = firstQuad;
    StoreFloatAsQuadword((u128*)&secondWeightQuad, secondWeight);
    secondWeightArg = secondWeightQuad;
    CopyQuadword((u128*)&secondQuad, second);
    secondArg = secondQuad;
    StoreQuadword((u128*)dst, AddWeightedVectors(firstWeightArg, firstArg, secondWeightArg, secondArg));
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
    f32 curveValue = self->assistCurve.Eval(g_currentLevel->assistLevel);
    f32 easyWeight = g_unitRange.Limit(curveValue);
    f32 hardWeight = 1.0f - easyWeight;
    StoreWeightedSum(&self->racePace.curve, hardWeight, &self->hardPace.curve, easyWeight, &self->easyPace.curve);
    self->racePace.range.Blend(hardWeight, self->hardPace.range, easyWeight, self->easyPace.range);
    f32 pace = self->racePace.range.Bound(self->racePace.curve.c[0]);
    self->paceTarget = pace;
    self->pace = pace;
}

// The sum of two vectors, each scaled by the x of its weight.
Quadword AddWeightedVectors(Quadword firstWeight, Quadword first, Quadword secondWeight, Quadword second)
{
    return Vu0::MulXSum(first, firstWeight, second, secondWeight);
}

// Sets up the lists that find objects by id.
void InitWorldHashLists(World* self)
{
    for (u32 i = 0; i < ARRAY_COUNT(self->hashLists); i++) {
        SetListLinkOffset(&self->hashLists[i], offsetof(BaseObject, nextHashed));
    }
}

// Sets up a new world: its pools of records, its lists and its default settings.
void InitWorld(World* self)
{
    InitObject(self);
    SetIopChannel2Setting(self, 0, 0);
    self->sweepAxes = (SweepAxis*)AllocateFrontMemory(SWEEP_AXIS_COUNT * sizeof(SweepAxis));
    self->contactPairFlags = (u8*)AllocateZeroedFrontMemory(WORLD_CONTACT_TABLE_COUNT * WORLD_CONTACT_TABLE_COUNT);
    InitContactTables(self);
    InitSlotPool(&self->contactRowPool, sizeof(ContactRow), 1024);
    InitSlotPool(&self->contactPool, sizeof(BodyContact), 256);
    InitSlotPool(&self->colliderAttachmentPool, sizeof(ColliderAttachment), 128);
    InitSlotPool(&self->queuedCallPool, sizeof(QueuedCall), 1024);
    InitSlotPool(&self->effectPool, sizeof(Effect), 384);
    InitAlignedSlotPool(&self->particleChunkPool, sizeof(ParticleChunk), 128);
    InitSlotPool(&self->particleSecondEndPool, PARTICLE_CHUNK_CAPACITY * sizeof(ParticleSecondEnd), 32);
    InitSlotPool(&self->animationPlayerPool, sizeof(AnimationPlayer), 256);
    InitSlotPool(&self->poseSourcePool, sizeof(OscillatorEntry), 1024);     // the largest kind
    InitSlotPool(&self->playingSoundPool, sizeof(PlayingSound), 128);
    InitSlotPool(&self->soundLevelEntryPool, sizeof(SoundLevelEntry), 32);
    InitSlotPool(&self->stateWalkerPool, sizeof(StateWalker), 256);
    InitSlotPool(&self->projectorPool, sizeof(TextureProjector), 32);
    InitSlotPool(&self->delayedEffectBurstPool, sizeof(DelayedEffectBurst), 32);
    InitSlotPool(&self->touchedPartLinkPool, sizeof(TouchedPartLink), 128);
    InitSlotPool(&self->objectFadePool, sizeof(ObjectFade), 256);
    self->regroupObjects = (PlacedObject**)AllocateFrontMemory(WORLD_REGROUP_CAPACITY * sizeof(PlacedObject*));
    SetListLinkOffset(&self->rootObjects, offsetof(BaseObject, next));
    SetListLinkOffset(&self->rootPlacedObjects, offsetof(PlacedObject, rootListLink));
    SetListLinkOffset(&self->stepClockRoots, offsetof(PlacedObject, rootListLink));
    SetListLinkOffset(&self->activeRoots, offsetof(PlacedObject, activeRootLink));
    SetListLinkOffset(&self->updatedObjects, offsetof(Collider, updatedLink));
    SetListLinkOffset(&self->bodies, offsetof(Collider, bodyLink));
    SetListLinkOffset(&self->animationPlayers, offsetof(AnimationPlayer, next));
    SetListLinkOffset(&self->stepClockAnimationPlayers, offsetof(AnimationPlayer, next));
    SetListLinkOffset(&self->endedAnimationPlayers, offsetof(AnimationPlayer, next));
    SetListLinkOffset(&self->stateWalkers, offsetof(StateWalker, worldNext));
    SetListLinkOffset(&self->playingSounds, offsetof(PlayingSound, link));
    SetListLinkOffset(&self->soundLevelEntries, offsetof(SoundLevelEntry, link));
    SetListLinkOffset(&self->lights, offsetof(Light, nextLight));
    SetListLinkOffset(&self->projectors, offsetof(TextureProjector, next));
    SetListLinkOffset(&self->delayedEffectBursts, offsetof(DelayedEffectBurst, link));
    SetListLinkOffset(&self->objectGroups, offsetof(ObjectGroup, groupLink));
    SetListLinkOffset(&self->bees, offsetof(Bee, beeLink));
    SetListLinkOffset(&self->pickups, offsetof(Pickup, link));
    SetListLinkOffset(&self->rats, offsetof(Rat, ratLink));
    SetListLinkOffset(&self->ratHoles, offsetof(RatHole, holeLink));
    SetListLinkOffset(&self->darts, offsetof(Dart, dartLink));
    SetListLinkOffset(&self->spirePoints, offsetof(SpirePoint, link));
    SetListLinkOffset(&self->rails, offsetof(Rail, link));
    SetListLinkOffset(&self->perchCurves, offsetof(PerchCurve, link));
    SetListLinkOffset(&self->lasers, offsetof(Laser, laserLink));
    SetListLinkOffset(&self->activeParticleSystems, offsetof(ParticleSystem, next));
    SetListLinkOffset(&self->freeParticleSystems, offsetof(ParticleSystem, next));
    SetListLinkOffset(&self->gameClockFades, offsetof(ObjectFade, link));
    SetListLinkOffset(&self->stepClockFades, offsetof(ObjectFade, link));
    SetListLinkOffset(&self->chickenHuntAgents, offsetof(ChickenHuntAgent, listLink));
    SetListLinkOffset(&self->runningScreenFlashes, offsetof(ScreenFlash, link));
    SetWorldGravityZ(self, (g_buttonCodeFlags & BUTTON_CODE_FLAG_LOW_GRAVITY) ? -900.0f : -1500.0f);
    self->fillColor.r = 0x10;
    self->fillColor.g = 0x10;
    self->fillColor.b = 0x40;
    self->ambientDarkLevel = 50.0f;
    self->soundBank = -1;
    self->levelMusicKey = NULL;
    self->hourglassVanishTime = 15.0f;
    self->sprintDuration = 180.0f;
    self->brightness = 1.0f;
    self->brightnessTarget = 1.0f;
    self->coinsEnabled = 1;
    self->allowedVaultRewards = VAULT_REWARD_ALL | VAULT_REWARD_INVISIBILITY
                                | VAULT_REWARD_CLUE_BOTTLE_MAGNET | VAULT_REWARD_SPARE_BITS;
}

// Tears down what the subsystems keep of a world before another one loads, and frees all of its
// memory.
void ResetWorldSubsystems(World* world)
{
    if (world) {
        ActivateControllableByIndex(-1);
        g_controllableCount = 0;
        g_player = NULL;
        g_padSelectFlags = 0;
        UpdatePadRouting();
        ClearCameraTrackedObjects(g_camera);
        ClearAimSpotList();
        ClearLeapTargetPointList();
        ClearClimbableList();
        ClearSneakTargetLists();
        StopAllSoundsAndWait();
        ResetGraphics();
        ShutDownScriptValuePools();
        ResetElementStack(&g_elementStack);
        ResetFrontMemory();
        CounterCaption* coinCaption = &g_coinCountCaption;
        TimerElement* timer = &g_timerElement;
        g_camera = NULL;
        g_raccoonLogo = NULL;
        g_stepScale = 1.0f;
        STORE_POINTER(&coinCaption->onDone, NULL);
        STORE_POINTER(&timer->onWarn, NULL);
        g_waitingSequenceCount = 0;
        coinCaption->doneArg = NULL;
        timer->onEnd = NULL;
    }
}

// Reads the level file's header: the size of the level's image data, which ends the file, and its
// key. The buffer for the data is taken at once, both because the image records read later point into
// it and because, as the first front allocation of a level, it lands at the same address every time:
// when the same level loads again (readImageData 0) its image data is still there, and the stream
// stops short of it.
void ReadLevelFileHeader(s32 readImageData, BufferedStream* stream)
{
    s32 size;
    s32 key;
    if (stream->mode == BUFFERED_STREAM_MODE_SECTORS) {
        if (readImageData == 0) {
            ReduceBufferedStreamBytesLeft(stream, g_levelImageTailBytes);
            stream->bytesToRead -= g_levelImageTailBytes;
        }
        size = ReadStreamS32(stream);
        key = ReadStreamS32(stream);
    } else {
        size = ReadStreamS32(stream);
        key = ReadStreamS32(stream);
        if (key != g_levelImageDataKey) {
            readImageData = 1;
        }
        if (readImageData == 0) {
            stream->bytesToRead = MaxInt(0, stream->bytesToRead - g_levelImageTailBytes);
        }
    }
    u8* data = (u8*)AllocateFrontMemory(size);
    g_levelImageDataKey = key;
    g_levelImageDataSize = size;
    g_levelImageData = data;
    g_levelImageDataWanted = readImageData;
}

// Reads the level's image data, the pixels and colors its image records point into, if
// ReadLevelFileHeader asked for it. Notes how much of the file is left there, for the next load of
// the same level to skip.
void ReadLevelImageData(BufferedStream* stream)
{
    if (g_levelImageDataWanted != 0) {
        g_levelImageTailBytes = stream->bytesToRead;
        AlignStreamPosition(stream, 16);
        ReadStreamBytes(stream, g_levelImageDataSize, g_levelImageData);
    }
}

// Sets the world's gravity vector to (0, 0, z).
void SetWorldGravityZ(World* self, f32 z)
{
    Vu0::Q(self->gravity) = Vu0::FromFloats(0.0f, 0.0f, z);
}

// Script built-in: sets a parameter of the level music.
void SetMusicParamBuiltin(void* unused, s32 index, s32 value)
{
    SetMusicParam(index, value);
}

// Script built-in: the value a parameter of the level music was last set to.
s32 GetMusicParamBuiltin(void* unused, s32 index)
{
    return GetMusicParam(index);
}

// Script built-in: reads a parameter of the level music back from the player.
void ReadBackMusicParamBuiltin(void* unused, s32 index, s32 value)
{
    ReadBackMusicParam(index, value);
}

// Whether a zone may not bring an object in because the world holds too many bodies already; an
// object whose id the zone names comes in all the same.
s32 IsWorldBodyLimitReached(World* self, BaseObject* obj, u32 matchesId)
{
    return (obj->desc->flags & CLASS_FLAG_COLLIDER) && self->bodyCount >= WORLD_BODY_LIMIT && matchesId == 0;
}

// Takes a collider attachment from the world's pool, zeroed.
ColliderAttachment* TakeColliderAttachment(World* self)
{
    void* record = TakePoolSlot(&self->colliderAttachmentPool);
    FillMemory(record, 0, sizeof(ColliderAttachment));
    return (ColliderAttachment*)record;
}

// Gives a chain of collider attachments, linked through nextOwn, back to the world.
void ReleaseColliderAttachments(World* self, ColliderAttachment* record)
{
    while (record) {
        ColliderAttachment* next = record->nextOwn;
        PushFreeSlot(&self->colliderAttachmentPool, record);
        record = next;
    }
}

// Takes a call record, a QueuedCall or an ObjectCallback, from the world's pool, zeroed.
void* TakeCallRecord(World* self)
{
    void* record = TakePoolSlot(&self->queuedCallPool);
    FillMemory(record, 0, sizeof(QueuedCall));
    return record;
}

// Gives a chain of call records back to the world.
void ReleaseCallRecords(World* self, QueuedCall* node)
{
    while (node) {
        QueuedCall* next = node->next;
        PushFreeSlot(&self->queuedCallPool, node);
        node = next;
    }
}

// Queues a call unless the same one is waiting already.
void AppendQueuedCallOnce(World* self, QueuedCallFn fn, void* arg, s32 secondArg, s32 thirdArg)
{
    QueuedCall* call = self->queuedCallHead;
    while (call) {
        if (call->fn == fn && call->arg == arg && call->secondArg == secondArg && call->thirdArg == thirdArg) {
            return;
        }
        call = call->next;
    }
    AppendQueuedCall(self, fn, arg, secondArg, thirdArg);
}

// Queues a call of a function with three arguments for the next RunQueuedCalls.
void AppendQueuedCall(World* self, QueuedCallFn fn, void* arg, s32 secondArg, s32 thirdArg)
{
    QueuedCall* call = (QueuedCall*)TakeCallRecord(self);
    call->fn = fn;
    call->arg = arg;
    call->secondArg = secondArg;
    call->thirdArg = thirdArg;
    if (self->queuedCallTail) {
        self->queuedCallTail->next = call;
    } else {
        self->queuedCallHead = call;
    }
    self->queuedCallTail = call;
}

// Removes the queued calls whose fields named by the mask (QueuedCallMatch bits) equal the values
// given.
void RemoveQueuedCalls(World* self, u32 mask, QueuedCallFn fn, void* arg, s32 secondArg, s32 thirdArg)
{
    QueuedCall* prev = NULL;
    QueuedCall* removed = NULL;
    QueuedCall* cur;
    QueuedCall* next;
    for (cur = self->queuedCallHead; cur; cur = next) {
        next = cur->next;
        for (s32 bit = QUEUED_CALL_MATCH_FN; bit < QUEUED_CALL_MATCH_THIRD_ARG << 1; bit <<= 1) {
            if (mask & bit) {
                switch (bit) {
                case QUEUED_CALL_MATCH_FN:
                    if (cur->fn != fn) {
                        goto keep;
                    }
                    break;
                case QUEUED_CALL_MATCH_ARG:
                    if (cur->arg != arg) {
                        goto keep;
                    }
                    break;
                case QUEUED_CALL_MATCH_SECOND_ARG:
                    if (cur->secondArg != secondArg) {
                        goto keep;
                    }
                    break;
                case QUEUED_CALL_MATCH_THIRD_ARG:
                    if (cur->thirdArg != thirdArg) {
                        goto keep;
                    }
                    break;
                }
            }
        }
        // It matches: move it to the removed chain.
        if (prev) {
            prev->next = next;
        } else {
            self->queuedCallHead = next;
        }
        if (!next) {
            self->queuedCallTail = prev;
        }
        cur->next = removed;
        removed = cur;
        continue;
    keep:
        prev = cur;
    }
    ReleaseCallRecords(self, removed);
}

// Runs the queued calls in order, including those they queue themselves.
void RunQueuedCalls(World* self)
{
    while (self->queuedCallHead) {
        QueuedCall* node = self->queuedCallHead;
        if (node == self->queuedCallTail) {
            self->queuedCallTail = NULL;
        }
        self->queuedCallHead = node->next;
        node->next = NULL;
        node->fn(node->arg, node->secondArg, node->thirdArg);
        ReleaseCallRecords(self, node);
    }
}

// Counts the delayed script calls down and evaluates those that are due. The variable
// scheduledCallsKey of the world's scope holds them, a list of (time left, expression) lists.
void RunDueDelayedScriptCalls(World* self, f32 elapsed)
{
    ScriptValue calls;
    ScriptValue lastResult;
    SetScriptSweepStart(&g_scriptCollector);
    LookupScriptVariable(self->scriptScope, self->scheduledCallsKey, 0, &calls);
    if (calls.tag != SCRIPT_TAG_LIST) {
        return;
    }
    // Count each entry down; run the ones that are due and blank them.
    ScriptCell* node;
    s32 anyDue = 0;
    for (node = calls.list; node; node = node->next) {
        ScriptCell* timeLeft = node->value.list;   // the entry: its time, then its expression
        f32 remaining = timeLeft->value.f - elapsed;
        if (remaining <= 0.0f) {
            anyDue = 1;
            lastResult = EvalScriptExpression(timeLeft->next, self->scriptScope);
            SetScriptValueTag(&node->value, SCRIPT_TAG_EMPTY_LIST);
        } else {
            SetScriptValueFloat(&timeLeft->value, remaining);
        }
    }
    if (!anyDue) {
        return;
    }
    // Drop the blanked entries and store the list back; a call may have added to it.
    LookupScriptVariable(self->scriptScope, self->scheduledCallsKey, 0, &calls);
    ScriptCell* head = calls.list;
    ScriptCell* prev = NULL;
    for (node = calls.list; node; node = node->next) {
        if (node->value.tag == SCRIPT_TAG_LIST) {
            prev = node;
        } else if (prev) {
            prev->next = node->next;
        } else {
            head = node->next;
        }
    }
    if (head != calls.list) {
        if (head) {
            SetScriptValueList(&calls, head);
        } else {
            SetScriptValueTag(&calls, SCRIPT_TAG_EMPTY_LIST);
        }
        AssignScriptVariable(self->scriptScope, self->scheduledCallsKey, &calls);
    }
}

// Takes a link for a part that touches a collider from the world's pool, zeroed.
TouchedPartLink* TakeTouchedPartLink(World* self)
{
    void* node = TakePoolSlot(&self->touchedPartLinkPool);
    FillMemory(node, 0, sizeof(TouchedPartLink));
    return (TouchedPartLink*)node;
}

// Gives a chain of those links back to the world.
void ReleaseTouchedPartLinks(World* self, TouchedPartLink* node)
{
    while (node) {
        TouchedPartLink* next = node->next;
        PushFreeSlot(&self->touchedPartLinkPool, node);
        node = next;
    }
}

// Makes copies of the source object ahead of time, as many as make up the total with it, and keeps
// them as the world's next batch for PopCloneFromBatch.
void PushCloneBatch(World* self, BaseObject* source, s32 total)
{
    CloneBatch batch;
    batch.count = total - 1;
    if (batch.count > 0) {
        batch.copies = (PlacedObject**)AllocateFrontMemory(batch.count * sizeof(PlacedObject*));
        for (s32 i = 0; i < batch.count; i++) {
            batch.copies[i] = (PlacedObject*)CreateObjectCopy(source, self, NULL);
        }
    }
    self->cloneBatches[self->cloneBatchCount++] = batch;
}

// Takes a copy from one of the world's batches.
PlacedObject* PopCloneFromBatch(World* self, s32 index)
{
    CloneBatch* batch = &self->cloneBatches[index];
    batch->count--;
    return batch->copies[batch->count];
}

// Collects the parts of the bodies whose bounding boxes touch the box between corner and
// otherCorner, for the collider skip: neither its own nor those of bodies it does not touch, and only
// the parts the filter takes, when there is one. The array (*out) is in back memory.
void GatherCollidersInBox(World* world, Collider* skip, Vec4* corner, Vec4* otherCorner,
                          ColliderFilterFn filter, void* arg, s32* count, Collider*** out)
{
    s32 size = world->colliderCount * sizeof(Collider*);
    ListWalk walk(&world->updatedObjects);
    Collider** cursor = *out = (Collider**)AllocateBackMemory(size);
    if (!skip
        || ((skip->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) == 0
            && (skip->body()->colliderFlags & COLLIDER_FLAG_BODY_UNTOUCHABLE) == 0)) {
        Vec4 lo;
        Vec4 hi;
        ScopeMarker scope;
        Vu0::Q(lo) = Vu0::Min(Vu0::Q(*corner), Vu0::Q(*otherCorner));
        Vu0::Q(hi) = Vu0::Max(Vu0::Q(*corner), Vu0::Q(*otherCorner));
        Collider* body;
        while ((body = (Collider*)walk.Next())) {
            if (body == skip) {
                continue;
            }
            if (body->boundsMin.x > hi.x || body->boundsMax.x < lo.x
                || body->boundsMin.y > hi.y || body->boundsMax.y < lo.y
                || body->boundsMin.z > hi.z || body->boundsMax.z < lo.z) {
                continue;
            }
            if (body->body()->colliderFlags & COLLIDER_FLAG_BODY_UNTOUCHABLE) {
                continue;
            }
            if (skip) {
                if (skip->descriptor()->ignoresContact(skip, body) != 0) {
                    continue;
                }
                if (body->descriptor()->ignoresContact(body, skip) != 0) {
                    continue;
                }
            }
            for (Collider* part = (Collider*)body->parts.head; part; part = (Collider*)part->partLink.next) {
                if (filter) {
                    if (filter(arg, part) == 0) {
                        continue;
                    }
                } else if ((part->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) != 0) {
                    continue;
                }
                *cursor++ = part;
            }
        }
    }
    *count = cursor - *out;
}

// The same for the bodies whose bounding spheres touch a sphere.
void GatherCollidersInSphere(World* world, Collider* skip, f32 radius, Vec4* center,
                             ColliderFilterFn filter, void* arg, s32* count, Collider*** out)
{
    s32 size = world->colliderCount * sizeof(Collider*);
    ListWalk walk(&world->updatedObjects);
    Collider** cursor = *out = (Collider**)AllocateBackMemory(size);
    if (!skip
        || ((skip->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) == 0
            && (skip->body()->colliderFlags & COLLIDER_FLAG_BODY_UNTOUCHABLE) == 0)) {
        Collider* body;
        while ((body = (Collider*)walk.Next())) {
            if (body == skip) {
                continue;
            }
            Vec4 offset;
            ScopeMarker scope;
            Vu0::Q(offset) = Vu0::Sub(Vu0::Q(*center), Vu0::Q(body->worldPos));
            f32 distanceSquared = Vu0::ToFloat(Vu0::Dot(Vu0::Q(offset), Vu0::Q(offset)));
            f32 reach = radius + body->outerRadius;
            if (reach * reach < distanceSquared) {
                continue;
            }
            if (body->body()->colliderFlags & COLLIDER_FLAG_BODY_UNTOUCHABLE) {
                continue;
            }
            if (skip) {
                if (skip->descriptor()->ignoresContact(skip, body) != 0) {
                    continue;
                }
                if (body->descriptor()->ignoresContact(body, skip) != 0) {
                    continue;
                }
            }
            for (Collider* part = (Collider*)body->parts.head; part; part = (Collider*)part->partLink.next) {
                if (filter) {
                    if (filter(arg, part) == 0) {
                        continue;
                    }
                } else if ((part->colliderFlags & COLLIDER_FLAG_PART_UNTOUCHABLE) != 0) {
                    continue;
                }
                *cursor++ = part;
            }
        }
    }
    *count = cursor - *out;
}

// Removes a contact table from the doubly linked list whose head is *head.
void UnlinkContactTable(BodyContactTable* table, BodyContactTable** head)
{
    BodyContactTable* before;
    if (!table->next) {
        before = table->prev;
    } else {
        table->next->prev = table->prev;
        before = table->prev;
    }
    if (before) {
        before->next = table->next;
    } else {
        *head = table->next;
    }
}

// Allocates the world's contact tables, all free.
void InitContactTables(World* self)
{
    BodyContactTable* tables = (BodyContactTable*)AllocateZeroedFrontMemory(WORLD_CONTACT_TABLE_COUNT * sizeof(BodyContactTable));
    self->contactTables = tables;
    self->freeContactTables = tables;
    for (s32 i = 0; i < WORLD_CONTACT_TABLE_COUNT; i++) {
        BodyContactTable* table = &self->contactTables[i];
        table->prev = (i < 1) ? NULL : table - 1;
        table->next = (i >= WORLD_CONTACT_TABLE_COUNT - 1) ? NULL : table + 1;
    }
}

// Puts a contact table at the head of the doubly linked list *head.
void PushContactTable(BodyContactTable* node, BodyContactTable** head)
{
    node->next = *head;
    node->prev = NULL;
    if (*head) {
        (*head)->prev = node;
    }
    *head = node;
}

// Gives a body a contact table.
BodyContactTable* TakeContactTable(World* world, Collider* body)
{
    BodyContactTable* table = world->freeContactTables;
    UnlinkContactTable(table, &world->freeContactTables);
    PushContactTable(table, &world->usedContactTables);
    table->owner = body;
    return table;
}

// Takes a body's contact table back: frees its contacts, with the rows about them in the other
// bodies' tables, and wakes the bodies it touched.
void ReleaseContactTable(World* world, BodyContactTable* table)
{
    ContactRow* row = table->head;
    if (row) {
        do {
            ContactRow* next = row->next;
            ContactRow* mirror = UnlinkContactRow(world, &row->other->contacts->head, table);
            if (row->head) {
                FreePooledContactChain(world, row->head);
                if (!(row->other->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) {
                    ResetRootRestFrames(row->other);
                }
                if (!(mirror->other->colliderFlags & COLLIDER_FLAG_TREE_LOCKED)) {
                    ResetRootRestFrames(mirror->other);
                }
            }
            mirror->head = NULL;
            row->head = NULL;
            PushFreeSlot(&world->contactRowPool, row);
            PushFreeSlot(&world->contactRowPool, mirror);
            row = next;
        } while (row);
    }
    // Clear the table's flags with every other table, at both orders of the pair.
    table->head = NULL;
    BodyContactTable** usedHead = &world->usedContactTables;
    s32 tableIndex = table - world->contactTables;
    BodyContactTable* used = *usedHead;
    while (used) {
        s32 usedIndex = used - world->contactTables;
        u8* pairFlags = world->contactPairFlags;
        u8* tableRow = &pairFlags[tableIndex * WORLD_CONTACT_TABLE_COUNT];
        u8* usedRow = &pairFlags[usedIndex * WORLD_CONTACT_TABLE_COUNT];
        usedRow[tableIndex] = 0;
        tableRow[usedIndex] = 0;
        used = used->next;
    }
    table->owner = NULL;
    UnlinkContactTable(table, usedHead);
    PushContactTable(table, &world->freeContactTables);
}

// Gives a default light the shared color, angles and levels.
static inline void SetDefaultLightLook(Light* light)
{
    SetLightColor(light, &g_defaultLightColor);
    SetLightBrightAngle(light, g_defaultLightBrightAngle);
    SetLightMidLevel(light, g_defaultLightMidLevel);
    SetLightMidAngle(light, g_defaultLightMidAngle);
    SetLightDarkLevel(light, g_defaultLightDarkLevel);
    SetLightDarkAngle(light, g_defaultLightDarkAngle);
}

// Creates lights for a level that has none, one of each kind of g_defaultLightKinds.
void CreateDefaultLights(World* self)
{
    Light* light;

    if (g_defaultLightKinds & LIGHT_KIND_BIT(LIGHT_KIND_DIRECTIONAL)) {
        light = (Light*)CreateObject(CLASS_LIGHT, self, NULL, CREATED_LIGHT_ID, -1);
        SetDefaultLightLook(light);
        SetLightDirection(light, &g_defaultLightDirection);
    }
    if (g_defaultLightKinds & LIGHT_KIND_BIT(LIGHT_KIND_POINT)) {
        light = (Light*)CreateObject(CLASS_LIGHT, self, NULL, CREATED_LIGHT_ID, -1);
        SetLightKind(light, LIGHT_KIND_POINT);
        SetDefaultLightLook(light);
        SetLightRange(light, &g_defaultPointLightRange);
        light->descriptor()->setPosition(light, &g_defaultLightPosition);
    }
    if (g_defaultLightKinds & LIGHT_KIND_BIT(LIGHT_KIND_SPOT_SQUARE)) {
        light = (Light*)CreateObject(CLASS_LIGHT, self, NULL, CREATED_LIGHT_ID, -1);
        SetLightKind(light, LIGHT_KIND_SPOT_SQUARE);
        SetDefaultLightLook(light);
        SetLightDirection(light, &g_defaultLightDirection);
        SetLightRange(light, &g_defaultSquareSpotLightRange);
        light->descriptor()->setPosition(light, &g_defaultLightPosition);
    }
    if (g_defaultLightKinds & LIGHT_KIND_BIT(LIGHT_KIND_SPOT_ROUND)) {
        light = (Light*)CreateObject(CLASS_LIGHT, self, NULL, CREATED_LIGHT_ID, -1);
        SetLightKind(light, LIGHT_KIND_SPOT_ROUND);
        SetDefaultLightLook(light);
        SetLightDirection(light, &g_defaultLightDirection);
        SetLightRange(light, &g_defaultRoundSpotLightRange);
        light->descriptor()->setPosition(light, &g_defaultLightPosition);
    }
}

// Skips the table of debug strings at the start of a level file; its count is there even without
// them.
void SkipDebugStrings(BufferedStream* stream)
{
    s32 count = ReadStreamU32(stream);
    if (g_scriptStreamHasDebugInfo) {
        for (s32 i = 1; i < count; i++) {
            SkipStreamString(stream);
        }
    }
}

#ifdef VERSION_EU
// Reads the text table. Every level file holds the game's whole text in its language (pal_text.h
// names the ids), so loading a level's file of another language is what changes the language.
void LoadTextTable(BufferedStream* stream)
{
    g_textTableCount = ReadStreamU16(stream);
    g_textTableEntries = (u16**)AllocateFrontMemory(g_textTableCount * sizeof(u16*));
    for (s32 i = 0; i < g_textTableCount; i++) {
        ReadStreamWideString(stream, (void**)&g_textTableEntries[i]);
    }
}

// Entry i of the text table; an empty string for an index out of range.
u16* GetTextTableEntry(s32 i)
{
    if (i >= 0 && i < g_textTableCount) {
        return g_textTableEntries[i];
    }
    return g_emptyText;
}
#endif

// Makes the spare coins and lucky charms that breakables and guards drop (ScatterPickups), copies of
// the level's first of each, started hidden.
void FillPickupDropPool(World* self)
{
    ClassCopyCount copyCounts[2] = { { CLASS_COIN_PICKUP, 35 }, { CLASS_LUCKY_CHARM_PICKUP, 5 } };
    for (u32 i = 0; i < ARRAY_COUNT(copyCounts); i++) {
        Pickup* source;
        for (source = (Pickup*)self->pickups.head; source; source = source->link.next) {
            if (source->notPooled == 0 && source->desc->head.id == copyCounts[i].classId) {
                break;
            }
        }
        if (!source) {
            continue;
        }
        for (s32 k = 0; k < copyCounts[i].count; k++) {
            Pickup* copy = (Pickup*)CreateObjectCopy(source, self, NULL);
            copy->initialState = PICKUP_STATE_GONE;    // hidden in the pool until dropped
            if (copy->desc->postLoad) {
                copy->desc->postLoad(copy);
            }
            copy->desc->start(copy);
        }
    }
}

// Loads a level from its file, whose header ReadLevelFileHeader has read, and starts it: reads the
// level's settings, script, resources and tree of objects, then its image data, and brings every
// object to life in two passes, postLoad over them all and then start, each followed by the calls
// it queued.
void LoadWorld(World* self, BufferedStream* stream)
{
    Rgba clearColor;
    ListFrame postLoadFrame;
    ListFrame startFrame;
    ResetAssistForLevel(&g_assistController);
    InitScriptValuePools();
    g_scriptStreamHasDebugInfo = ReadStreamU8(stream);
    self->soundBank = ReadStreamS16(stream);
    SkipDebugStrings(stream);
#ifdef VERSION_EU
    LoadTextTable(stream);
#endif
    // The camera, and the effects' helpers, which wait outside the tree.
    g_camera = (Camera*)CreateObject(CLASS_CAMERA, self, NULL, CREATED_CAMERA_ID, -1);
    for (s32 i = 0; i < POOLED_EFFECT_OWNER_COUNT; i++) {
        BaseObject* pooled = CreateObject(CLASS_EFFECT_SYSTEM, self, NULL, CREATED_EFFECT_SYSTEM_ID, -1);
        pooled->desc->removeFromParent(pooled);
    }
    for (s32 i = 0; i < POOLED_PARTICLE_SYSTEM_COUNT; i++) {
        BaseObject* pooled = CreateObject(CLASS_PARTICLE_SYSTEM, self, NULL, CREATED_PARTICLE_SYSTEM_ID, -1);
        pooled->desc->removeFromParent(pooled);
    }
    // The level's data.
    LoadScriptEntryTable(self, stream);
    ReadPropertyRecords(self, stream);
    ReadOptionalDiscFileKey(stream, &self->commentaryKey);
    ReadStreamString(stream, (u8**)&self->creditsText);
    ReadOptionalDiscFileKey(stream, &self->levelMusicKey);
#ifdef VERSION_EU
    for (s32 k = 0; k < WORLD_VOICE_KEY_COUNT; k++) {
        ReadOptionalDiscFileKey(stream, &g_worldVoiceKeys[k]);
    }
#endif
    LoadGraphics(stream);
    LoadChildObjects(self, NULL, stream);
    ReadLevelImageData(stream);
    // Its sounds, and the images that stay in the GS's memory.
    if (self->soundBank >= 0) {
        EnsureSoundBankLoaded(self->soundBank);
    }
    if (self->musicOn == 0) {
        SilenceLevelMusic();
    }
    LoadLevelMusic(self->levelMusicKey);
    SendResidentImages();
    // Its lights and colors.
    if (IsListEmpty(&self->lights)) {
        CreateDefaultLights(self);
    }
    self->fillColor.a = 0x80;
    clearColor = self->fillColor;
    BuildScreenClearPacket(g_frameClearPacket, &clearColor, 0);
    self->ambientDarkLevel *= 1.0f / 255.0f;
    self->ambientMidLevel *= 1.0f / 255.0f;
    // Bring the objects to life.
    FillPickupDropPool(self);
    RunQueuedCalls(self);
    for (BaseObject* object = (BaseObject*)self->rootObjects.head; object; object = object->next) {
        if (object->desc->postLoad) {
            object->desc->postLoad(object);
        }
    }
    RunQueuedCalls(self);
    // Starting an object may change the list.
    BeginListWalk(&startFrame, &self->rootObjects);
    BaseObject* object;
    while ((object = NextInList<BaseObject>(&startFrame))) {
        object->desc->start(object);
    }
    EndListWalk(&startFrame);
    RunQueuedCalls(self);
    ApplyLevelEntryAssist(&g_assistController);
    ResumeElementStackState(&g_elementStack);
    if (!g_warpMenu.current && g_saveData->episodeIndex != EPISODE_PROLOGUE) {
        // Keeps 512 KiB in reserve while the level is loaded.
        AllocateZeroedFrontMemory(0x80000);
    }
    UpdateCameraLocation(g_camera);
    UpdateWorldContacts(self, 0);
    StartLevelMusic(self->levelMusicKey);
    StartWorldSoundEntries(self);
}

#ifdef VERSION_EU
// The key of one of the level's voices; an empty one for an index out of range.
DiscFileKey* GetWorldVoiceKey(u32 i)
{
    if (i < WORLD_VOICE_KEY_COUNT) {
        return g_worldVoiceKeys[i];
    }
    return &g_emptyVoiceKey;
}
#endif

// Clips a segment in clip space to the clip volume. Returns 0 when nothing of it is left.
s32 ClipSegmentToPlanes(Vec4* ends)
{
    for (u32 i = 0; i < ARRAY_COUNT(g_clipVolumePlanes); i++) {
        const Vec4* plane = &g_clipVolumePlanes[i];
        f32 distance[2];
        s32 k;
        for (k = 0; k < 2; k++) {
            distance[k] = ends[k].x * plane->x + ends[k].y * plane->y + ends[k].z * plane->z + ends[k].w * plane->w;
        }
        if (distance[0] >= 0.0f && distance[1] >= 0.0f) {
            continue;
        }
        if (distance[0] < 0.0f && distance[1] < 0.0f) {
            return 0;
        }
        // Move the end outside onto the plane; t is where the segment crosses it, from end 1 to end 0.
        f32 t = distance[1] / (distance[1] - distance[0]);
        if (distance[0] >= 0.0f) {
            f32 u = 1.0f - t;
            ends[1].x = t * ends[0].x + u * ends[1].x;
            ends[1].y = t * ends[0].y + u * ends[1].y;
            ends[1].z = t * ends[0].z + u * ends[1].z;
            ends[1].w = t * ends[0].w + u * ends[1].w;
        } else {
            f32 u = 1.0f - t;
            ends[0].x = t * ends[0].x + u * ends[1].x;
            ends[0].y = t * ends[0].y + u * ends[1].y;
            ends[0].z = t * ends[0].z + u * ends[1].z;
            ends[0].w = t * ends[0].w + u * ends[1].w;
        }
    }
    return 1;
}

// Draws a line between two points of the world, for debugging paths (path_curve.cpp).
void DrawProjectedLine(Vec4* from, Vec4* to, const Rgba* color, Camera* camera, s32 depthTest)
{
    ProjectedLine line;
    s32 k;
    line.world[0] = *from;
    line.world[0].w = 1.0f;
    line.world[1] = *to;
    line.world[1].w = 1.0f;
    for (k = 0; k < 2; k++) {
        Vu0::Q(line.clip[k]) = TransformVector4(&camera->viewProjection, Vu0::Q(line.world[k]));
    }
    if (ClipSegmentToPlanes(line.clip) != 0) {
        // Divide by w and map to the screen. The projection's scale and offset leave the GS's
        // coordinates in the low bits of the floats, which DrawLineSegment takes as words.
        Vec4* screen = line.clip;
        for (k = 0; k < 2; k++) {
            f32 inverseW = 1.0f / screen->w;
            screen->x = screen->x * inverseW * g_projectionScale[0] + g_projectionOffset[0];
            screen->y = screen->y * inverseW * g_projectionScale[1] + g_projectionOffset[1];
            screen->z = screen->z * inverseW * g_projectionScale[2] + g_projectionOffset[2];
            screen++;
        }
        line.color = *color;
        DrawLineSegment(*(s32*)&line.clip[0].x, *(s32*)&line.clip[0].y, *(s32*)&line.clip[0].z,
                        *(s32*)&line.clip[1].x, *(s32*)&line.clip[1].y, *(s32*)&line.clip[1].z,
                        &line.color, depthTest);
    }
}

// Draws a curve, given by its ends and their tangents, as lines through PROJECTED_CURVE_SAMPLES
// points, for debugging paths.
void DrawProjectedCurve(Vec4* start, Vec4* startTangent, Vec4* end, Vec4* endTangent, const Rgba* color,
                        Camera* camera, s32 unused, f32 duration)
{
    SampledCurve curve;

    SampleHermiteSegment(duration, start, startTangent, end, endTangent, PROJECTED_CURVE_SAMPLES, curve.points,
                      0.0f, duration);
    for (u32 i = 1; i < PROJECTED_CURVE_SAMPLES; i++) {
        curve.color = *color;
        DrawProjectedLine(&curve.points[i - 1], &curve.points[i], &curve.color, camera, 1);
    }
}

// Sets the light every surface gets in its middle tone, and has the cached lighting collected again.
void SetWorldAmbientMidLevel(World* self, f32 level)
{
    self->ambientMidLevel = level;
    g_lightingChangeFrame = g_frameCount;
}

// The same for the dark tone.
void SetWorldAmbientDarkLevel(World* self, f32 level)
{
    self->ambientDarkLevel = level;
    g_lightingChangeFrame = g_frameCount;
}

// Sets the sound level, in place of the one the pushed levels give, at once and with the music at its
// full volume.
void SetWorldSoundLevel(World* self, f32 level)
{
    self->soundLevel = level;
    g_previousSoundLevel = SOUND_LEVEL_SETTLED;
    SetVolumeChannelFactor(VOLUME_ROW_SOUND_LEVEL, VOLUME_CHANNEL_MUSIC, 1.0f);
    SendIopSoundLevel((s32)(self->soundLevel + 0.5f));
}

// Script built-in: whether the level with the id has been visited.
s32 IsLevelVisited(void* unused, s32 levelId)
{
    return GetLevelProgressFlags(levelId) & LEVEL_FLAG_VISITED;
}

// Script built-in: whether the treasure key of the level with the id has been found.
s32 IsKeyFound(void* unused, s32 levelId)
{
    return GetLevelProgressFlags(levelId) & LEVEL_FLAG_KEY;
}

// Script built-in: whether the vault of the level with the id has been opened.
s32 IsVaultOpened(void* unused, s32 levelId)
{
    return GetLevelProgressFlags(levelId) & LEVEL_FLAG_VAULT;
}

// Script built-in: whether the Master Thief Sprint of the level with the id has been beaten.
s32 IsSprintBeaten(void* unused, s32 levelId)
{
    return GetLevelProgressFlags(levelId) & LEVEL_FLAG_SPRINT;
}

// Script built-in: whether the key of the level with the id is unlocked. A level's goals come in order: the
// visit, the key, the vault and the Master Thief Sprint; one is unlocked once every earlier goal the
// level has is done.
// Bug: this and the two below look at what is done in the current level, not in the one with the id.
s32 IsKeyUnlocked(void* unused, s32 levelId)
{
    u32 has = GetLevelGoals(levelId);
    u32 needed = LEVEL_FLAG_VISITED;
    return (has & LEVEL_FLAG_KEY) && (needed & g_currentLevel->flags) == needed;
}

// Script built-in: whether the vault of the level with the id is unlocked.
s32 IsVaultUnlocked(void* unused, s32 levelId)
{
    u32 has = GetLevelGoals(levelId);
    u32 needed = has & (LEVEL_FLAG_VISITED | LEVEL_FLAG_KEY);
    return (has & LEVEL_FLAG_VAULT) && (needed & g_currentLevel->flags) == needed;
}

// Script built-in: whether the Master Thief Sprint of the level with the id is unlocked.
s32 IsSprintUnlocked(void* unused, s32 levelId)
{
    u32 has = GetLevelGoals(levelId);
    u32 needed = has & (LEVEL_FLAG_VISITED | LEVEL_FLAG_KEY | LEVEL_FLAG_VAULT);
    return (has & LEVEL_FLAG_SPRINT) && (needed & g_currentLevel->flags) == needed;
}

// Script built-in: keeps a value under a key in a level's record of the save. A level has room for
// four keys; a value under a fifth is dropped.
void SetLevelSavedValue(void* unused, s32 levelId, s32 key, s32 value)
{
    LevelProgress* record = GetLevelProgress(levelId);
    if (record) {
        LevelSavedValue* found = NULL;
        for (u32 i = 0; i < LEVEL_SAVED_VALUE_COUNT; i++) {
            LevelSavedValue* slot = &record->savedValues[i];
            if (!found && slot->key == 0) {
                found = slot;
                continue;
            }
            if (slot->key == key) {
                found = slot;
                break;
            }
        }
        if (found) {
            found->key = key;
            found->value = value;
        }
    }
}

// Script built-in: the value SetLevelSavedValue kept under a key, or 0.
s32 GetLevelSavedValue(void* unused, s32 levelId, s32 key)
{
    LevelProgress* record = GetLevelProgress(levelId);
    if (record) {
        LevelSavedValue* slot = record->savedValues;
        for (u32 i = 0; i < LEVEL_SAVED_VALUE_COUNT; i++) {
            if (slot->key == key) {
                return slot->value;
            }
            slot++;
        }
    }
    return 0;
}

// Script built-in: whether the episode has been visited (one of its levels entered).
s32 IsEpisodeVisited(void* unused, s32 episode)
{
    return g_saveData->episodes[episode].flags & EPISODE_FLAG_VISITED;
}

// Script built-in: whether the episode's boss is beaten.
s32 IsBossBeaten(void* unused, s32 episode)
{
    return g_saveData->episodes[episode].flags & EPISODE_FLAG_BOSS_BEATEN;
}

// Script built-in: the save's completion percentage.
s32 GetSaveCompletionPercent(void* unused)
{
    return ComputeCompletionPercent(g_saveData);
}

// Script built-in: scatters a random number of coins around a point.
void ScatterRandomCoins(void* unused, s32 minCount, s32 maxCount, void* center)
{
    s32 count = RandomIntInRange(minCount, maxCount);
    if (count != 0) {
        ScatterPickups(g_currentWorld, CLASS_COIN_PICKUP, (Vec4*)center, count, NULL);
    }
}

// Script built-in: sets the current level's assist level.
void SetAssistLevelBuiltin(f32 level)
{
    SetAssistLevel(&g_assistController, level);
}

// Script built-in: the current level's assist level.
void GetAssistLevelBuiltin(void* unused, f32* out)
{
    *out = g_currentLevel->assistLevel;
}

// Script built-in: sets the current level's extra-life meter, clamped to 0..1.
void SetExtraLifeMeter(void* unused, f32 level)
{
    g_currentLevel->extraLifeMeter = ClampToRange(&g_unitRange, level);
}

// Script built-in: the current level's extra-life meter.
void GetExtraLifeMeter(void* unused, f32* out)
{
    *out = g_currentLevel->extraLifeMeter;
}

// Takes a hold on PAD_SELECT_SCENE, which while held takes the pad from the controlled object, the
// camera and the pause, as during a cutscene.
void AcquirePadSelectFlag(World* self)
{
    if (++self->padSelectHolds == 1) {
        SetPadSelectFlags(PAD_SELECT_SCENE);
    }
}

// Drops a hold on PAD_SELECT_SCENE.
void ReleasePadSelectFlag(World* self)
{
    if (--self->padSelectHolds == 0) {
        ClearPadSelectFlags(PAD_SELECT_SCENE);
    }
}

// Whether anything holds PAD_SELECT_SCENE: guards then do not see Sly and hits do not count.
s32 IsPadSelectFlagHeld(World* self)
{
    return self->padSelectHolds > 0;
}

// Script built-in: whether there is a streamed voice.
void GetStreamVoicePresent(void* unused, s32* out)
{
    *out = HasStreamVoice();
}

// Sets the world's brightness at once.
void SetWorldBrightness(World* self, f32 brightness)
{
    self->brightnessTarget = brightness;
    self->brightness = brightness;
}

// Fades the world's brightness to a new level.
void SetWorldBrightnessTarget(World* self, f32 brightness)
{
    self->brightnessTarget = brightness;
}

// Ends the active step sequence when it is a framed caption or a cutscene, by popping its screen. A
// conversation's screen is the player's own to pop (ControlPlayer).
void PopActiveSequenceElement(World* world)
{
    StepSequence* sequence = g_binocucomScreen.sequence;
    if (sequence && sequence->state != SEQUENCE_STATE_CLOSING) {
        if (sequence->mode == SEQUENCE_MODE_FRAMED_CAPTION || sequence->mode == SEQUENCE_MODE_CUTSCENE) {
            PopStackElement(&g_elementStack);
        }
    }
}

// Script built-in: shows a page of the pause menu whose answer goes to a state walker.
void ShowPauseMenuPageForWalker(void* unused, s32 page, s32 walker)
{
    PauseMenu* menu = &g_pauseMenuElement;
    STORE_WORD(&menu->walker, walker);
    SetPauseMenuLayerPage(menu, PAUSE_MENU_LAYER_MENU, page);
}

// Takes a hold on the letterbox bars, which show while anything holds them.
void ShowLetterbox(World* self)
{
    if (++self->letterboxHolds == 1) {
        SetScreenElementHoldTime(&g_letterboxElement, 0.0f);
        g_letterboxElement.vt->show(&g_letterboxElement);
    }
}

// Drops a hold on the letterbox bars.
void HideLetterbox(World* self)
{
    if (--self->letterboxHolds == 0) {
        g_letterboxElement.vt->hide(&g_letterboxElement);
    }
}

// Script built-in: pushes a sound level.
SoundLevelEntry* PushSoundLevelBuiltin(World* self, s32 level)
{
    return PushSoundLevel(level);
}

// Script built-in: removes a sound level PushSoundLevelBuiltin returned.
void RemoveSoundLevelBuiltin(World* self, SoundLevelEntry* entry)
{
    ReleaseSoundLevelGradually(entry);
}

// Has an object show its screen elements from now on, in place of the last one.
void SetWorldHudOwner(World* self, PlacedObject* owner)
{
    self->hudOwner = owner;
}

// Has the object whose turn it is show its screen elements, each frame.
void UpdateWorldHud(World* self)
{
    PlacedObject* owner = self->hudOwner;
    if (owner) {
        PlacedObjectFn showScreenElements = owner->descriptor()->showScreenElements;
        if (showScreenElements) {
            showScreenElements(owner);
        }
    }
}

// Lets Sly use a vault reward in this level again; rewardBit is the number of its VaultReward bit.
void AllowWorldVaultReward(World* self, s32 rewardBit)
{
    self->allowedVaultRewards |= 1 << rewardBit;
}

// Keeps Sly from using a vault reward in this level.
void DisallowWorldVaultReward(World* self, s32 rewardBit)
{
    self->allowedVaultRewards &= ~(1 << rewardBit);
}

// Script property: the lucky charms Sly wears.
void GetSavedLuckyCharms(void* unused, s32* out)
{
    *out = g_saveData->luckyCharms;
}

// Script property: the lives Sly has.
void GetSavedLives(void* unused, s32* out)
{
    *out = g_saveData->lives;
}
