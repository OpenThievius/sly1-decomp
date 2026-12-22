// SPDX-License-Identifier: CC0-1.0
// Light (g_lightClass; descriptor 0x620 bytes, parent PlacedObject), a light of the scene. The
// world keeps every light in World::lights; each frame UploadLightVolumes sorts them, groups them
// by kind and sends the point lights' positions and the spot lights' planes to VU0, and
// CollectLightsForSphere picks the ones that reach a model part (DrawModelPart) or a vertex batch
// (SelectVertexBatchLights), whose VU1 packets then take each picked light's own packet
// (RefreshLightShape). A light has a kind (LightKind: directional, point, square or round spot
// [inference]), a color in HSV, three falloff levels and angles and a range, all of them script
// properties (RegisterObjectProperties), and a flag (`value`) that makes it dynamic. The world
// creates default lights when its level has none (CreateLights), and each portrait arc makes one to
// light the speaker it shows (CreateArcLight).
//
// Fields follow the parent's and end at the size the descriptor gives; the pads keep every
// field at its offset. Its set-up also uses PlacedObject::flags (include/placed_object.h).
#ifndef LIGHT_H
#define LIGHT_H

#include "placed_object.h"

#include "shapes.h"   // Quad16 (packet)

// The world list's link (next, previous), which the copy method keeps through the parent's copy.
struct Light;
struct LightListLink { Light* next; Light* prev; };

// What kind of light a light is (Light::mode): what RefreshLightShape uploads,
// which bounds UpdateLightBounds finds and which VU0 test CollectLightsForSphere gives its
// group (UploadLightVolumes groups 3 with 2).
enum LightKind {
    LIGHT_KIND_DIRECTIONAL = 0,      // [inference] a directional light: its direction; it reaches
                                    // every visibility area, and every sphere untested
    LIGHT_KIND_POINT = 1,            // [inference] a point light: falloff over its range at its position;
                                    // UploadLightVolumes sends its negated position and range (one
                                    // quadword) for the microprogram at 0x60
    LIGHT_KIND_SPOT_SQUARE = 2,      // [inference] a spot light, square falloff across it; its six
                                    // planes are sent for the microprogram at 0x168
    LIGHT_KIND_SPOT_ROUND = 3,       // [inference] a spot light, round falloff across it
};

// Which falloff lines of a light have a level (Light::shape, RefreshLightShape);
// CollectLightsForSphere returns the highest among the lights it finds.
enum LightShape {
    LIGHT_SHAPE_THIRD_ONLY = 0,     // only the third falloff line has a level
    LIGHT_SHAPE_SECOND = 1,         // the second angle and level are non-zero
    LIGHT_SHAPE_FIRST = 2,          // the first angle and level (the color's value) are non-zero
};

// A light group's flags; CollectLightsForSphere leaves out a group with one its skipMask lacks.
enum LightGroupFlag {
    LIGHT_GROUP_STATIC = 1,         // the lights are not dynamic
    LIGHT_GROUP_KEYED = 2,          // the lights' second sort key is set
    LIGHT_GROUP_FROZEN = 4,         // the lights have PLACED_FLAG_FROZEN
};

// Where a light's falloff is full and where it reaches zero: FitUnitRampBetweenPair fits the
// line that is 1 at the first and 0 at the second.
struct LightFalloff {
    f32 fullAt;
    f32 zeroAt;
};

// The planes of a light's volume (Light::planes), and the quadwords of its VIF packet (Light::packet).
#define LIGHT_PLANE_COUNT 6
#define LIGHT_PACKET_CAPACITY 32

struct Light : PlacedObject {
    s32 mode;               // LightKind; 0 at setup
    s32 shape;              // LightShape: 2 with a first level and angle, 1 with a second, else 0 (RefreshLightShape)
    Vec4 hsv;               // hue, saturation and value, 0 to 255 (SetLightColor, ConvertHsv255ToRgb255); the value is the first level
    f32 secondLevel;        // paired with secondAngle
    f32 thirdLevel;         // paired with 360 less thirdAngle
    f32 firstAngle;         // 180.0 at setup
    f32 secondAngle;        // 240.0 at setup
    f32 thirdAngle;         // 180.0 at setup
    s32 value;              // nonzero, the light is dynamic: its group lacks LIGHT_GROUP_STATIC, it sets
                            // g_lightCount (UploadLightVolumes) and only then is its area mask kept
                            // (UpdateLightBounds); zero, it is static, and a change to it stamps
                            // g_lightingChangeFrame (NoteLightLightingChange) so that the parts' cached
                            // lighting is collected again. A script flag (SetLightValue); the first key
                            // CompareObjectsForSort sorts the lights by; compared by the copy method
    s32 sortKey;            // the second sort key; nonzero, its group is keyed (UploadLightVolumes)
    Vec4 givenDirection;    // the direction SetLightDirection stores; direction is its negated unit vector
    Vec4 direction;         // the light's unit direction in its own frame, for the directional and spot kinds (RefreshLightShape); g_unitZVector at setup
    LightFalloff range;     // the distances the light is full to and reaches zero at: 200.0 and 2000.0 at setup
    f32 outerAngle;         // 60.0 at setup
    f32 innerAngle;
    Vec4 upVector;          // the up direction RefreshLightShape takes with it; g_unitYVector at setup
    f32 tangentX;
    f32 tangentY;
    LightFalloff innerRatioRoot; // zeroAt 1.0 at set-up
    LightFalloff innerRatioX; // zeroAt 1.0 at set-up
    LightFalloff innerRatioY; // zeroAt 1.0 at set-up
    Vec4 planes[LIGHT_PLANE_COUNT]; // the four sides (BuildFrustumSideNormals), the far and the near plane, each with its distance in w;
                            // a spot light sends them to VU0 (UploadLightVolumes)
    s32 mask;               // the visibility areas it reaches (QueryVisibilityAreaMask; all 28 bits for a directional light)
    u8 reservedAfterMask[12];
    union {
        Vec4 axis;          // a spot light's axis, scaled by half the range to its middle (UpdateLightBounds)
        Mat3 basis;         // the frame RefreshLightShape builds from the direction and the up hint
    };
    // One field named twice: the eight bytes a copy keeps (CopyLight) are the world list's
    // link itself (next, prev), so a copied light stays where it was in World::lights.
    union {
        LightListLink saved;   // kept through a copy
        Light* next;        // the next in the world's list (World::lights)
    };
    s32 packetSize;         // DetachPacketBuffer's count for the packet below
    Quad16 packet[LIGHT_PACKET_CAPACITY]; // the VIF packet RefreshLightShape writes (its color, falloff lines, its kind's data
                            // and the start of its kind's microprogram), which the lit draws reference
                            // (DrawModelPart, BuildLitVertexPacket)
};

typedef char check_Light[sizeof(Light) == 0x620 ? 1 : -1];

#endif
