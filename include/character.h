// SPDX-License-Identifier: CC0-1.0
// Character: a controllable on legs, the base of Sly (player.h), the agents (agent.h) and the hover blaster
// (hover_blaster.h), with the gait clips and foot probes such a body is posed by.
#ifndef CHARACTER_H
#define CHARACTER_H

#include "controllable.h"
#include "anim_curve.h"
#include "ramp_profile.h"

struct Agent;     // agent.h
struct Animation; // animation.h
struct Character;

// The types of the methods Character adds.
typedef void (*CharacterFn)(Character* self);
typedef s32 (*CharacterTestFn)(Character* self);
typedef s32 (*CharacterContactTestFn)(Character* self, BodyContact* contact, s32 side);
typedef s32 (*AgentTestFn)(Agent* self);

// The methods Character adds.
#define CHARACTER_DESCRIPTOR_SLOTS \
    CharacterFn buildHeadingMatrix; /* headingMatrix from heading */ \
    CharacterTestFn getContactAnchorMode; /* the angular anchor's mode while it responds to a contact */ \
    CharacterContactTestFn isGroundContact; /* whether it stands on the contact */ \
    AgentTestFn canSeeTarget;       /* an agent's; 0 for the others */

// The descriptor of Character, the player and the hover blaster.
struct CharacterDescriptor {
    ClassHead head;
    u32 flags;
    s32 size;
    OBJECT_DESCRIPTOR_SLOTS
    PLACED_OBJECT_DESCRIPTOR_SLOTS
    COLLIDER_DESCRIPTOR_SLOTS
    CONTROLLABLE_DESCRIPTOR_SLOTS
    CHARACTER_DESCRIPTOR_SLOTS
};

// A body on legs: Sly and every agent (and the hover blaster, which carries Sly's rig). It turns
// about the vertical toward its heading, stands on the ground on a probe vertex below its collision
// mesh, and takes that mesh's shape from another collider's, one per state (targetShape).
struct Character : Controllable {
    PlacedObject* leftFoot; // leftFootTip, or leftAnkle on a character without one
    PlacedObject* rightFoot; // likewise
    PlacedObject* leftHand;
    PlacedObject* rightHand; // Sly's holds the cane
    PlacedObject* leftAnkle; // the end of the leg's two-bone chain
    PlacedObject* rightAnkle;
    PlacedObject* leftFootTip; // the ball of the foot, which carries the ankle and the toe; only Sly has one
    PlacedObject* rightFootTip;
    f32 stickHeading;       // the heading the stick asks for
    f32 stickLevel;         // how far the stick is pushed
    f32 heading;            // the angle about z it turns toward
    f32 headingWeight;      // how much of headingVelocity its ground contact takes, 0 to 1: less the further it has to turn
    Vec4 headingVelocity;   // the walk, in the heading's frame and backward (the ground's motion under it)
    f32 cameraGroundHeight; // the height of the ground, from which the camera's look point is measured (CapturePlayerPose)
    Mat3 headingMatrix;     // the rotation it turns toward

    s32 groundContact;      // it stands on the ground
    f32 groundContactTime;  // the clock when it last did
    Vec4 groundContactPoint;
    Vec4 groundContactNormal;
    Collider* groundContactPart;
    f32 stepPhase;          // the walk cycle's phase, 0 to 1 (PlayFootstepSound)
    f32 stepSoundHoldTime;  // no step sounds until g_footstepSoundMinInterval after this clock time
    f32 probeDepth;         // how far below the lowest vertex the probe vertex is put
    s32 probeIndex;         // the probe vertex's index: the mesh's last vertex
    Vec4* probeVertex;      // the probe vertex in the world (in meshCopy)
    Vec4* lowestVertex;     // the lowest of the others, in the world
    Collider* targetShape;  // the shape its mesh moves toward; without one it neither stands nor takes contacts at the probe
    RampProfileHead turnRamp;
    PaddedQuadratic headingWeightCurve; // headingWeight as a quadratic of the angle left to turn
    f32 gravityScale;       // on the world's gravity (SetCharacterGravityScale). An agent starts with 1.5 stored
                            // but not applied, so it falls as the world does unless its level sets one
    RampProfileHead sinkRamp; // how fast the ground may let the probe vertex sink to its resting depth
    RampProfileHead restRamp; // how fast the ground pushes a sunk probe vertex up again
    u8 reserved[4];

    const CharacterDescriptor* descriptor() const { return (const CharacterDescriptor*)desc; }
};

// Returns the point a character turns about: where it stands on the ground, or in the air its probe vertex.
inline Vec4* GetStancePoint(Character* self)
{
    if (self->groundContact) {
        return &self->groundContactPoint;
    }
    return self->probeVertex;
}

// One clip of a gait blend (CreateGaitBlend): Sly's run, barrel and rail moves and Muggshot's
// chase. The clips form a grid of slopes by speeds (GAIT_CLIP); a clip that is missing leaves its
// place out of the blend.
enum GaitSlope { GAIT_SLOPE_LEVEL, GAIT_SLOPE_UP, GAIT_SLOPE_DOWN, GAIT_SLOPE_COUNT };
enum GaitSpeed { GAIT_SPEED_SLOW, GAIT_SPEED_FAST, GAIT_SPEED_COUNT };
#define GAIT_CLIP_COUNT (GAIT_SLOPE_COUNT * GAIT_SPEED_COUNT)
#define GAIT_CLIP(slope, speed) ((slope) * GAIT_SPEED_COUNT + (speed)) // a clip's place in the grid

// The two parts of a foot's cycle in a gait clip.
enum FootPhase { FOOT_PHASE_PLANTED, FOOT_PHASE_SWINGING, FOOT_PHASE_COUNT };

struct GaitClip {
    f32 weight;             // its weight in the blend (SetBlendItemWeights)
    Animation* anim;
    Vec4 velocity;          // the ground's motion under him: the clip's own, reversed, per second
    Vec4 footMidpoint;      // the midpoint of where the two feet come down
    BlendKeyRange leftFoot[FOOT_PHASE_COUNT];
    BlendKeyRange rightFoot[FOOT_PHASE_COUNT];
};

// How a foot of Sly's meets the ground. The first part places it while he stands
// (MeasurePlayerFootProbe, ProbePlayerFootGround), the second before he is drawn (BuildFootProbe,
// KeepNearestFootProbeHit, PlaceFootAtProbeHit).
struct FootProbe {
    Animation* animation;   // the clip this was measured in
    s32 inReach;            // the leg reaches the line through the foot
    f32 legReach;           // how far it reaches from hipPoint
    Vec4 footPoint;         // where the clip sets the foot down, in Sly's frame
    Vec4 hipPoint;          // the hip, for the foot as it is set down
    Vec4 segmentStart;      // the part of the line that the leg reaches
    Vec4 segmentEnd;
    s32 valid;              // the rest is set
    Vec4 footEnd;           // the line from below the foot up the leg
    Vec4 hipEnd;
    f32 length;             // of that line
    ColliderSpan span;      // the nearest ground on it; its time is FOOT_PROBE_NO_HIT when there is none
};

typedef char check_FootProbe[sizeof(FootProbe) == 0x100 ? 1 : -1];
typedef char check_Character[sizeof(Character) == 0x720 ? 1 : -1];
typedef char check_CharacterDescriptor[sizeof(CharacterDescriptor) == 0x170 ? 1 : -1];

#endif
