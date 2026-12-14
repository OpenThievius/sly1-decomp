// SPDX-License-Identifier: CC0-1.0
// Class 0x51 (g_lightClass; descriptor 0x620 bytes, parent 0x02), a light of the scene. The world
// keeps every light in World::lights; each frame UploadLightVolumes sorts them, groups them by kind
// and sends the point lights' positions and the spot lights' planes to VU0, and
// CollectLightsForSphere picks the ones that reach a model part (DrawModelPart) or a vertex batch
// (SelectVertexBatchLights), whose VU1 packets then take each picked light's own packet
// (RefreshLightShape). A light has a kind (LightKind: directional, point, square or round spot
// [inference]), a color in HSV, three falloff levels and angles and a range, all of them script
// properties (FillObjectPropertyTable), and a flag (`value`) that makes it dynamic. The world
// creates default lights when its level has none (CreateLights), and each portrait arc makes one
// to light the speaker it shows (CreateArcLight). Written for this project from what the game's
// code does.
//
// Fields follow the parent's and end at the size the descriptor gives; the pads keep every
// field at its offset. Its set-up also uses class 0x02's flags word at 0x2C8
// (include/placed_object.h).
#ifndef LIGHT_H
#define LIGHT_H

#include "placed_object.h"

#include "shapes.h"   // Quad16

// Eight bytes that the copy method keeps through the parent's copy, moved unaligned.
struct __attribute__((packed)) LightSaved { s32 a; s32 b; };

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

struct Light : PlacedObject {
    s32 mode;               // 0x2D0: LightKind; 0 at setup
    s32 shape;              // 0x2D4: LightShape: 2 with a first level and angle, 1 with a second, else 0 (RefreshLightShape)
    u8 pad2D8[0x2E0 - 0x2D8];
    union {
        u32 color[4];       // 0x2E0: as words (SetLightColor)
        Vec4 hsv;           // 0x2E0: hue, saturation and value, 0 to 255 (ConvertHsv255ToRgb255); the value is the first level
    };
    f32 secondLevel;        // 0x2F0: paired with secondAngle
    f32 thirdLevel;         // 0x2F4: paired with 360 less thirdAngle
    f32 firstAngle;         // 0x2F8: 180.0 at setup
    f32 secondAngle;        // 0x2FC: 240.0 at setup
    f32 thirdAngle;         // 0x300: 180.0 at setup
    s32 value;              // 0x304: nonzero, the light is dynamic: its group lacks LIGHT_GROUP_STATIC, it sets
                            // g_lightCount (UploadLightVolumes) and only then is its area mask kept
                            // (UpdateLightBounds); zero, it is static, and a change to it stamps
                            // g_lightingChangeFrame (NoteLightLightingChange) so that the parts' cached
                            // lighting is collected again. A script flag (SetLightValue); the first key
                            // CompareObjectsForSort sorts the lights by; compared by the copy method
    s32 sortKey;            // 0x308: the second sort key; nonzero, its group is keyed (UploadLightVolumes)
    u8 pad30C[0x310 - 0x30C];
    Quad16 givenDirection;  // 0x310: the direction SetLightDirection stores; direction is its negated unit vector
    Quad16 direction;       // 0x320: the light's unit direction in its own frame, for the directional and spot kinds (RefreshLightShape); g_unitZVector at setup
    f32 rangeMin;           // 0x330: 200.0 at setup
    f32 rangeMax;           // 0x334: 2000.0 at setup
    f32 outerAngle;         // 0x338: 60.0 at setup
    f32 innerAngle;         // 0x33C
    Quad16 upVector;        // 0x340: the up direction RefreshLightShape takes with it; g_unitYVector at setup
    f32 tangentX;           // 0x350
    f32 tangentY;           // 0x354
    f32 innerRatioRoot;     // 0x358
    f32 innerRatioRootEnd;  // 0x35C: 1.0 at set-up
    f32 innerRatioX;        // 0x360
    f32 innerRatioXEnd;     // 0x364: 1.0 at set-up
    f32 innerRatioY;        // 0x368
    f32 innerRatioYEnd;     // 0x36C: 1.0 at set-up
    Vec4 planes[6];         // 0x370: the four sides (BuildFrustumSideNormals), the far and the near plane, each with its distance in w;
                            // a spot light sends them to VU0 (UploadLightVolumes)
    s32 mask;               // 0x3D0: the visibility areas it reaches (QueryVisibilityAreaMask; all 28 bits for a directional light)
    u8 pad3D4[0x3E0 - 0x3D4];
    union {
        Quad16 axis;        // 0x3E0: a spot light's axis, scaled by half the range to its middle (UpdateLightBounds)
        Mat3 basis;         // 0x3E0: the frame RefreshLightShape builds from the direction and the up hint
    };
    // One field named twice: the eight bytes a copy keeps (CopyLight) are the world list's
    // link itself (next, prev), so a copied light stays where it was in World::lights.
    union {
        LightSaved saved;   // 0x410: kept through a copy
        Light* next;        // 0x410: the next in the world's list (World::lights)
    };
    u32 packetSize;         // 0x418: DetachPacketBuffer's count for the packet below
    u8 pad41C[0x420 - 0x41C];
    Quad16 packet[0x20];    // 0x420: the VIF packet RefreshLightShape writes (its color, falloff lines, its kind's data
                            // and the start of its kind's microprogram), which the lit draws reference
                            // (DrawModelPart, BuildLitVertexPacket)
};

typedef char check_Light[sizeof(Light) == 0x620 ? 1 : -1];

void InitLight(Light* self);                       // init method
void RegisterLight(Light* self);                   // register method
void UnregisterLight(Light* self);                 // unregister method
void CopyLight(Light* self, Light* other);         // copy method
void RefreshLight(Light* self);                    // world-frame method

#endif
