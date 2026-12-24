// SPDX-License-Identifier: CC0-1.0
// The race cars and the Cooper Van (vehicle.cpp, vehicle_effects.cpp, vehicle_update.cpp). The van with its roof
// turret is in turret_van.h.
#ifndef VEHICLE_H
#define VEHICLE_H

#include "controllable.h"
#include "scalar_math.h"
#include "shapes.h"
#include "value_range.h"

struct Agent;            // agent.h
struct EffectSpawner;    // effect_spawner.h
struct PathCurveObject;  // path_curve_object.h
struct PlayingSound;     // playing_sound.h
struct PointGraphObject; // point_graph_object.h
struct PointObject;      // point_object.h
struct StateGraph;       // state_graph.h
struct StateWalker;      // state_walker.h
struct ZoneShape;        // transform_object.h

// Vehicle::kind.
enum VehicleKind {
    VEHICLE_KIND_RACE = 0,  // a race of laps with nitros (At the Dog Track, A Desperate Race)
    VEHICLE_KIND_TALLY = 1, // Burning Rubber: the van rams computers with Square and has to break
                            // g_vehicleTallyGoal of them before the fire slugs do
    VEHICLE_KIND_PLAIN = 2  // neither
};

// How the progress of a race is counted, from 0 to 1.
#define RACE_MARKERS_PER_LAP 3
#define RACE_PROGRESS_PER_MARKER 0.1f

// Vehicle::mode.
enum VehicleMode {
    VEHICLE_MODE_IDLE = 0,  // stands still
    VEHICLE_MODE_PATH = 1,  // follows its path by itself
    VEHICLE_MODE_PAD = 2    // driven by the player
};

// A wheel of a vehicle, on a strut that lets it move between its rest position and strutTop.
struct VehicleWheel {
    PlacedObject* part;         // the wheel, steered and spinning
    PlacedObject* suspensionBone; // the bone of the body that moves with the wheel without its spin, or null
    PointObject* strutTop;      // the highest the wheel's center can go
    s32 contactStamp;           // Vehicle::contactStamp of the contact pass it last touched the ground in
    Vec4 placedPos;             // where the wheel is drawn, in the vehicle's frame
    Vec4 contactPoint;          // the ground contact, in the world
    Vec4 contactNormal;
    Vec4 groundVelocity;        // the ground's own velocity at contactPoint
    f32 turnRate;               // radians a second, targetSpeed over the wheel's radius
    f32 turnAngle;
    f32 spinParticlesOwed;      // particles due from the wheel spin emitter; only whole ones are emitted
    f32 trailParticlesOwed;     // the same from the trail emitter
};

// PathMarker::kind.
enum PathMarkerKind {
    PATH_MARKER_KIND_LAP = 0,       // passed in order; the first one ends a lap
    PATH_MARKER_KIND_ZONE = 1       // ground with its own grip, top speed and wheel particles
};

// A marker on a vehicle's track (Vehicle::markers). The lap markers form a ring through previous,
// numbered from the first (Vehicle::firstMarker).
struct PathMarker {
    s32 kind;               // PathMarkerKind
    ZoneShape* item;        // the shape the vehicle's position is tested against
    s32 inside;             // whether the vehicle was inside it last frame
    s32 index;              // a lap marker's: 0 for the first, and one more than that of previous for the others
    f32 pathLength;         // a lap marker's distance along the path
    PathMarker* previous;   // the lap marker passed just before this one
    f32 grip;               // a zone's, in place of Vehicle::grip
    f32 maxSpeed;           // a zone's
    BaseObject* spinEmitter; // a zone's, in place of Vehicle::spinEmitter
    BaseObject* trailEmitter; // a zone's, in place of Vehicle::trailEmitter
};

// How fast a rival drives over a race: a share of its top speed, as a quadratic of the race's
// progress (0 to 1), kept within a range.
struct VehiclePace {
    PaddedQuadratic curve;
    ValueRange range;
    u8 reserved[8];
};

// The two paces a race's own pace is blended from, by the level's assist level.
struct VehicleBasePaces {
    VehiclePace hard;       // with no assist
    VehiclePace easy;       // with full assist
};

// Vehicle::wheels.
enum VehicleWheelIndex {
    VEHICLE_WHEEL_FRONT_RIGHT = 0,
    VEHICLE_WHEEL_FRONT_LEFT = 1,
    VEHICLE_WHEEL_REAR_RIGHT = 2,
    VEHICLE_WHEEL_REAR_LEFT = 3,
    VEHICLE_WHEEL_COUNT
};

#define VEHICLE_MARKER_CAPACITY 16
#define VEHICLE_PUSHED_CAPACITY 8

// A car: the racers of At the Dog Track and A Desperate Race, and the Cooper Van. It rides on four
// sprung wheels, driven by the pad or by itself along a path, with laps, places and nitros in a race
// and a ram that knocks other bodies away.
struct Vehicle : Controllable {
    f32 frontWheelRadius;
    f32 rearWheelRadius;
    f32 maxSpeed;
    f32 sideLimit;          // the furthest it goes from the path's center line
    PaddedQuadratic assistCurve; // the easy pace's weight, as a quadratic of the level's assist level
    VehicleBasePaces basePaces;
    VehiclePace racePace;   // the two blended, for this race
    PlacedObject* shadow;   // kept upright however the vehicle tilts
    f32 targetHeading;      // the heading it steers to
    f32 targetSpeed;
    f32 steerAngle;         // the front wheels'
    s32 contactStamp;       // counts the contact passes that redid the vehicle's contacts; a wheel stamped with it
                            // touches the ground now
    VehicleWheel wheels[VEHICLE_WHEEL_COUNT];
    PathCurveObject* path;  // the center line of the track
    f32 pathLength;
    f32 pathTime;           // its place on path, as a time of the curve
    f32 pathDistance;       // the same as a length
    f32 sideOffset;         // how far it is to the left of the center line
    f32 sideTarget;         // the side offset it aims for
    PathCurveObject* racingLine; // the curve it follows when nobody is in the way
    f32 racingLineTime;     // its place on racingLine
    f32 uprightTime;        // the clock when it last stood upright
    f32 nitroTime;          // the clock when it last used a nitro
    s32 nitros;             // the nitros it holds
    f32 pace;               // the share of maxSpeed it drives at along the path
    f32 paceTarget;
    f32 paceChangeTime;     // the clock when paceTarget is chosen again
    f32 grip;
    f32 pushedTime;         // the clock when another vehicle last rammed it
    s32 markerCount;
    PathMarker markers[VEHICLE_MARKER_CAPACITY];
    PathMarker* firstMarker; // the finish line
    PathMarker* currentMarker; // the last lap marker it passed
    PathMarker* activeZone; // the zone it is in, or null
    s32 lap;
    s32 lapCount;           // the laps of the race
    s32 place;              // its place among the vehicles, 1 for the first
    s32 placeCount;         // how many vehicles there are
    f32 placeChangeTime;    // the clock when place last changed
    EffectSpawner* nitroEffect; // fades over the boost
    BaseObject* spinEmitter; // sent the particles of the spinning wheels
    BaseObject* trailEmitter; // sent particles by how fast the wheels move over the ground
    u8 reserved1[8];
    PlacedObject* frontAxle; // drawn stretched between the front wheels
    PlacedObject* rearAxle;
    s32 kind;               // a VehicleKind
    s32 mode;               // a VehicleMode
    f32 modeStartTime;      // the clock when the mode was set; unused
    PointGraphObject* pathGraph; // unused
    u8 reserved2[4];
    StateGraph* walkerGraph;
    StateWalker* walker;    // the van's own animation: at rest, and the ram's attack
    Collider* bumper;       // the ram: the bodies it touches are knocked away (PushVehicleContacts)
    s32 pushedCount;
    Collider* pushed[VEHICLE_PUSHED_CAPACITY]; // the bodies the ram has knocked away, each once
    BodyContact* ramContacts; // the ram's contacts since the last update
    Agent* partner;         // the driver, Murray: pickups fly to him, and the key scenes are his
    PlayingSound* slideSound; // the tires
    PlayingSound* engineRevSound; // louder and higher with speed
    PlayingSound* engineIdleSound; // fades with speed
    u8 reserved3[4];
    f32 slidePitchOffset;   // a slight detuning, so that no two vehicles sound alike
    f32 engineRevPitchOffset;
    f32 engineIdlePitchOffset;
    f32 unusedPitchOffset;
    f32 wheelLoad;          // how much weight the wheels carry, 0 in the air to 1
    f32 soundSpeed;         // the speed the engine sounds follow, eased, as a share of g_engineSoundFullSpeed
    u8 reserved4[12];
};

// Whether a wheel (VehicleWheelIndex) is one of the front pair.
inline s32 IsFrontWheel(s32 wheel)
{
    return wheel < VEHICLE_WHEEL_REAR_RIGHT;
}

typedef char check_PathMarker[sizeof(PathMarker) == 0x28 ? 1 : -1];
typedef char check_VehicleWheel[sizeof(VehicleWheel) == 0x60 ? 1 : -1];
typedef char check_VehiclePace[sizeof(VehiclePace) == 0x20 ? 1 : -1];
typedef char check_Vehicle[sizeof(Vehicle) == 0xBB0 ? 1 : -1];

// Returns how far a vehicle is through its race, from 0 to 1, by the lap markers it has passed.
inline f32 GetRaceProgress(const Vehicle* self)
{
    s32 markersPassed = (self->lap - 1) * RACE_MARKERS_PER_LAP + self->currentMarker->index;
    return ClampBetween((f32)markersPassed * RACE_PROGRESS_PER_MARKER, 0.0f, 1.0f);
}

#endif
