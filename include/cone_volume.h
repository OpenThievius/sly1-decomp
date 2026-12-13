// SPDX-License-Identifier: CC0-1.0
// Class 0x51 (ConeVolume) (descriptor 0x620 bytes, parent 0x02), an object with two camera-style tuning
// vectors (+0x320, +0x340) and a state value at +0x304 that the copy method compares and keeps through
// a copy. Written for this project from what retail's code does (matching/config/us/classes.tsv).
//
// Fields follow the parent's and end at the size the descriptor gives; the pads keep every
// field at its retail offset. Its set-up also uses class 0x02's flags word at 0x2C8
// (include/placed_object.h).
#ifndef CONE_VOLUME_H
#define CONE_VOLUME_H

#include "placed_object.h"

#include "shapes.h"   // Quad16

// Eight bytes that the copy method keeps through the parent's copy; retail moves them unaligned.
struct __attribute__((packed)) ConeVolumeSaved { s32 a; s32 b; };

// What kind of light a cone volume is (ConeVolume::mode): what RefreshConeVolumeShape uploads,
// which bounds UpdateConeVolumeBounds finds and which VU0 test CollectLightsForSphere gives its
// group (UploadLightVolumes groups 3 with 2).
enum ConeVolumeMode {
    CONE_MODE_DIRECTIONAL = 0,      // [inference] a directional light: its direction; it reaches
                                    // every value leaf, and every sphere untested
    CONE_MODE_POINT = 1,            // [inference] a point light: falloff over its range at its position;
                                    // UploadLightVolumes sends its negated position and range (one
                                    // quadword) for the microprogram at 0x60
    CONE_MODE_SPOT_SQUARE = 2,      // [inference] a spot light, square falloff across it; its six
                                    // planes are sent for the microprogram at 0x168
    CONE_MODE_SPOT_ROUND = 3,       // [inference] a spot light, round falloff across it
};

// Which falloff lines of a cone volume have a level (ConeVolume::shape, RefreshConeVolumeShape);
// CollectLightsForSphere returns the highest among the lights it finds.
enum ConeVolumeShape {
    CONE_SHAPE_THIRD_ONLY = 0,      // only the third falloff line has a level
    CONE_SHAPE_SECOND = 1,          // the second angle and level are non-zero
    CONE_SHAPE_FIRST = 2,           // the first angle and level (the color's value) are non-zero
};

struct ConeVolume : PlacedObject {
    s32 mode;               // 0x2D0: ConeVolumeMode; 0 at setup
    s32 shape;              // 0x2D4: ConeVolumeShape: 2 with a first level and angle, 1 with a second, else 0 (RefreshConeVolumeShape)
    u8 pad2D8[0x2E0 - 0x2D8];
    union {
        u32 color[4];       // 0x2E0: as words (SetConeVolumeColor)
        Vec4 hsv;           // 0x2E0: hue, saturation and value, 0 to 255 (ConvertHsv255ToRgb255); the value is the first level
    };
    f32 secondLevel;        // 0x2F0: paired with secondAngle
    f32 thirdLevel;         // 0x2F4: paired with 360 less thirdAngle
    f32 firstAngle;         // 0x2F8: 180.0 at setup
    f32 secondAngle;        // 0x2FC: 240.0 at setup
    f32 thirdAngle;         // 0x300: 180.0 at setup
    s32 value;              // 0x304: compared by the copy method; nonzero, the light is dynamic (the first key
                            // CompareObjectsForSort sorts the lights by)
    s32 sortKey;            // 0x308: the second sort key; nonzero, its group is keyed (UploadLightVolumes)
    u8 pad30C[0x310 - 0x30C];
    Quad16 givenDirection;  // 0x310: the direction SetConeVolumeDirection stores; direction is its negated unit vector
    Quad16 direction;       // 0x320: the cone's unit direction in its own frame (RefreshConeVolumeShape); g_unitZVector at setup
    f32 rangeMin;           // 0x330: 200.0 at setup
    f32 rangeMax;           // 0x334: 2000.0 at setup
    f32 outerAngle;         // 0x338: 60.0 at setup
    f32 innerAngle;         // 0x33C
    Quad16 upVector;        // 0x340: the up direction RefreshConeVolumeShape takes with it; g_unitYVector at setup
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
    s32 mask;               // 0x3D0: the value lists' mask where it is (QueryValueListMask; all 28 bits in mode 0)
    u8 pad3D4[0x3E0 - 0x3D4];
    union {
        Quad16 axis;        // 0x3E0: the cone's axis, scaled by half the range to its middle (UpdateConeVolumeBounds)
        Mat3 basis;         // 0x3E0: the frame RefreshConeVolumeShape builds from the direction and the up hint
    };
    // One field named twice: the eight bytes a copy keeps (CopyConeVolume) are the world list's
    // link itself (next, prev), so a copied volume stays where it was in World::coneVolumes.
    union {
        ConeVolumeSaved saved;  // 0x410: kept through a copy
        ConeVolume* next;   // 0x410: the next in the world's list (World::coneVolumes)
    };
    u32 packetSize;         // 0x418: DetachPacketBuffer's count for the packet below
    u8 pad41C[0x420 - 0x41C];
    Quad16 packet[0x20];    // 0x420: the VIF packet RefreshConeVolumeShape writes
};

typedef char check_ConeVolume[sizeof(ConeVolume) == 0x620 ? 1 : -1];

void InitConeVolume(ConeVolume* self);                       // init method
void RegisterConeVolume(ConeVolume* self);                   // register method
void UnregisterConeVolume(ConeVolume* self);                 // unregister method
void CopyConeVolume(ConeVolume* self, ConeVolume* other);    // copy method
void RefreshConeVolume(ConeVolume* self);                    // world-frame method

#endif
