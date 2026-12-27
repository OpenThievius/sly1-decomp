// SPDX-License-Identifier: CC0-1.0
// Light: a light of the scene. The game shades in three tones: a surface that turns away from a
// light goes from bright (the light's own color) over the middle tone (the surface's color) to
// dark, each tone fading in over an angle of its own. The world keeps its lights in World::lights;
// each frame UploadLightVolumes groups them and sends their volumes to VU0, and
// CollectLightsForSphere picks the ones that reach a model part or a vertex batch, whose VU1
// packets then call each light's own packet (RebuildLightPacket).
#ifndef LIGHT_H
#define LIGHT_H

#include "placed_object.h"
#include "shapes.h"   // Quad16

// The link in World::lights.
struct Light;
struct LightListLink { Light* next; Light* prev; };

enum LightKind {
    LIGHT_KIND_DIRECTIONAL = 0,     // from one direction everywhere
    LIGHT_KIND_POINT = 1,           // from its position, fading with the distance
    LIGHT_KIND_SPOT_SQUARE = 2,     // a pyramid of light, fading toward its sides
    LIGHT_KIND_SPOT_ROUND = 3,      // a cone of light, fading toward its rim
};

// The brightest tone a light gives (Light::brightestTone), and the brightest among the lights
// that reach a part, which says how many passes the part needs.
enum LightTone {
    LIGHT_TONE_DARK = 0,
    LIGHT_TONE_MID = 1,
    LIGHT_TONE_BRIGHT = 2,
};

// A light group's flags; CollectLightsForSphere takes a group only when its caller allows them all.
enum LightGroupFlag {
    LIGHT_GROUP_STATIC = 1,         // the lights are not dynamic
    LIGHT_GROUP_SKIPS_SKINNED = 2,  // the lights leave skinned parts (the characters) unlit
    LIGHT_GROUP_FROZEN = 4,         // the lights have PLACED_FLAG_FROZEN
};

// Where a falloff is full and where it reaches zero (FitFalloffLine).
struct LightFalloff {
    f32 fullAt;
    f32 zeroAt;
};

// Light::planes: four sides, then the far and the near plane.
#define LIGHT_PLANE_SIDE_COUNT 4
#define LIGHT_PLANE_FAR 4
#define LIGHT_PLANE_NEAR 5
#define LIGHT_PLANE_COUNT 6
#define LIGHT_PACKET_CAPACITY 32    // Light::packet, in quadwords

struct Light : PlacedObject {
    s32 kind;               // LightKind
    s32 brightestTone;      // LightTone
    Vec4 hsv;               // hue in degrees, saturation and value from 0 to 255; the value is the bright tone's level
    f32 midLevel;           // the middle tone's level, 0 to 255
    f32 darkLevel;          // the dark tone's level, 0 to 255
    f32 brightAngle;        // the width in degrees of the bright tone about the direction to the light; 180 at set-up
    f32 midAngle;           // the middle tone's; 240 at set-up
    f32 darkAngle;          // the dark tone's, about the direction away from the light; 180 at set-up
    s32 dynamic;            // the light moves or changes: the parts collect it every frame. A static one is
                            // kept in their cached lighting, which a change to it makes them collect again
    s32 skipsSkinned;       // the light leaves skinned parts unlit
    Vec4 propertyDirection; // the direction as the level or a script gives it
    Vec4 direction;         // the unit vector toward the light, in its own frame
    LightFalloff range;     // the distances the light is full to and reaches zero at; 200 and 2000 at set-up
    f32 outerAngle;         // the spot's whole angle, in degrees; 60 at set-up
    f32 innerAngle;         // the angle within which a square spot is at full strength (UpdateLightConeTangents)
    Vec4 upVector;          // turns the square spot about its axis
    f32 tangentX;           // the tangent of half the outer angle
    f32 tangentY;
    LightFalloff roundFalloff; // the round spot's falloff across the cone, by the square of the ratio to the rim
    LightFalloff squareFalloffX; // the square spot's falloff across it, as ratios to the side
    LightFalloff squareFalloffY;
    Vec4 planes[LIGHT_PLANE_COUNT]; // a spot's volume in the world: its four sides, its far and its near plane,
                            // each a unit normal with its distance in w
    s32 areaMask;           // the visibility areas a dynamic light reaches (UpdateLightAreaMask); unused
    u8 reservedAfterMask[12];
    union {
        Vec4 axis;          // basis.r[0], the spot's axis
        Mat3 basis;         // the spot's frame, from its direction and up vector
    };
    // The link in World::lights, which a copied light keeps (CopyLight).
    union {
        LightListLink listLink;
        Light* nextLight;   // the next in the world's list
    };
    s32 packetSize;
    Quad16 packet[LIGHT_PACKET_CAPACITY]; // the VIF packet that lights a batch: the color, the tones' lines,
                            // the kind's data and the start of the kind's microprogram
};

typedef char check_Light[sizeof(Light) == 0x620 ? 1 : -1];

#endif
