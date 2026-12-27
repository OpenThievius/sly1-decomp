// SPDX-License-Identifier: CC0-1.0
// The lights of the scene (light.h): their setters, their frames and areas in the world, and the packet
// each lights a batch with.
#include "common.h"
#include "object_motion.h"
#include "light.h"
#include "world.h"
#include "fpu.h"
#include "placed_object.h"
#include "vu0.h"
#include "packet_writer.h"
#include "scalar_math.h"
#include "visibility_area_tree.h"
#include "functions/material.h"
#include "functions/base_object.h"
#include "functions/light.h"
#include "functions/camera.h"
#include "functions/matrix.h"
#include "functions/placed_object.h"
#include "functions/object_list.h"
#include "functions/packet_writer.h"
#include "functions/math_helpers.h"
#include "functions/vif_writer.h"
#include "functions/visibility_area_tree.h"
#include "functions/cosine.h"
#include "functions/global_tables.h"
#include "functions/light_groups.h"
#include "functions/render_frame.h"
#include "functions/tangent.h"
#include "math_constants.h"
#include "vu_programs.h"
#include "libm.h"

#define LIGHT_EPSILON 0.0001f           // below this an angle, a level or a length counts as zero
#define LIGHT_SPOT_NEAR_DISTANCE 50.0f  // a spot light's near plane
#define LIGHT_SPOT_MAX_ANGLE 175.0f

// Where a light's packet puts what its microprogram needs, in the vertex packet's area for the pass:
// the color, the two quadwords of the tones' lines, then what its kind needs.
#define LIGHT_VU_COLOR VERTEX_PACKET_PASS_PARAMS_ADDR
#define LIGHT_VU_FALLOFF_LINES (VERTEX_PACKET_PASS_PARAMS_ADDR + 1)
#define LIGHT_VU_MODE_DATA (VERTEX_PACKET_PASS_PARAMS_ADDR + 3)
#define LIGHT_VU_POINT_POSITION (LIGHT_VU_MODE_DATA + 1)
#define LIGHT_VU_SPOT_DIRECTION (LIGHT_VU_MODE_DATA + 2)
#define LIGHT_VU_SPOT_VIEW (LIGHT_VU_MODE_DATA + 3)

// Sets up a light: directional, 200 to 2000 far, 60 degrees wide.
void InitLight(Light* self)
{
    ForceGroupOn(self);
    self->kind = LIGHT_KIND_DIRECTIONAL;
    self->direction = g_unitZVector;
    self->upVector = g_unitYVector;
    self->range.fullAt = 200.0f;
    self->range.zeroAt = 2000.0f;
    self->midAngle = 240.0f;
    self->brightAngle = 180.0f;
    self->darkAngle = 180.0f;
    self->outerAngle = 60.0f;
    UpdateLightConeTangents(self);
    InitPlacedObject(self);
}

// A light's packet and the areas it reaches follow its world frame.
void ComputeLightWorldFrame(Light* self)
{
    ComputePlacedObjectWorldFrame(self);
    RebuildLightPacket(self);
    UpdateLightAreaMask(self);
}

// Takes the light off the world's list.
void RemoveLightFromWorldList(Light* self)
{
    RemoveFromList(&self->world->lights, self);
    NoteStaticLightChange(self);
}

// Puts the light on the world's list.
void AddLightToWorldList(Light* self)
{
    AppendToList(&self->world->lights, self);
    RecomputeObjectFrame(self);
}

// The light entered the live tree.
void RegisterLight(Light* self)
{
    RegisterPlacedObject(self);
    AddLightToWorldList(self);
}

// The light left the live tree.
void UnregisterLight(Light* self)
{
    UnregisterPlacedObject(self);
    RemoveLightFromWorldList(self);
}

// Makes the light a copy of another. It keeps its own place in the world's list, and leaves the list for the
// copy when it turns static or dynamic, so that what it lit is lit again.
void CopyLight(Light* self, Light* other)
{
    s32 changed = IsObjectAttached(self) && self->dynamic != other->dynamic;
    if (changed) {
        RemoveLightFromWorldList(self);
    }
    LightListLink keep = self->listLink;
    CopyPlacedObject(self, other);
    self->listLink = keep;
    if (changed) {
        AddLightToWorldList(self);
    }
}

// The line y = intercept + slope * x through two points; level at y0 when the x's are the same.
void FitLineThroughPoints(f32 x0, f32 y0, f32 x1, f32 y1, f32* intercept, f32* slope)
{
    if (AreFloatsNearlyEqual(x0, x1, LIGHT_EPSILON)) {
        *slope = 0.0f;
        *intercept = y0;
    } else {
        f32 fitSlope = (y1 - y0) / (x1 - x0);
        *slope = fitSlope;
        *intercept = y0 - fitSlope * x0;
    }
}

// The curve y = offset + scale / x through two points; level at y0 when there is none.
void FitReciprocalThroughPoints(f32 x0, f32 y0, f32 x1, f32 y1, f32* offset, f32* scale)
{
    if (AreFloatsNearlyEqual(x0, x1, LIGHT_EPSILON) || fabsf(x0) < LIGHT_EPSILON || fabsf(x1) < LIGHT_EPSILON) {
        *scale = 0.0f;
        *offset = y0;
        return;
    }
    f32 fitScale = (x0 * x1) * (y1 - y0) / (x0 - x1);
    *scale = fitScale;
    *offset = y0 - fitScale / x0;
}

// The line of a falloff: 1 at fullAt, 0 at zeroAt.
void FitFalloffLine(LightFalloff* self, f32* intercept, f32* slope)
{
    FitLineThroughPoints(self->fullAt, 1.0f, self->zeroAt, 0.0f, intercept, slope);
}

// The line of a tone between two angles in degrees, each with its level from 0 to 255: over cos + cos^3 of
// half the angle, which the lighting microprograms compute.
void FitLineThroughAngleSamples(f32 angle0, f32 level0, f32 angle1, f32 level1, f32* intercept, f32* slope)
{
    f32 sample0 = Cosine(angle0 * HALF_RADIANS_PER_DEGREE);
    sample0 += sample0 * sample0 * sample0;
    f32 sample1 = Cosine(angle1 * HALF_RADIANS_PER_DEGREE);
    sample1 += sample1 * sample1 * sample1;
    FitLineThroughPoints(sample0, level0 * LEVEL_255_TO_UNIT, sample1, level1 * LEVEL_255_TO_UNIT, intercept, slope);
}

// Has every part's cached lighting collected again when the light is static.
void NoteStaticLightChange(Light* self)
{
    if (self->dynamic == 0) {
        g_lightingChangeFrame = g_frameCount;
    }
}

// One number for each falloff of a spot: across a square one's two directions, across a round one, and with the
// distance.
struct SpotFalloffs {
    f32 sideX;
    f32 sideY;
    f32 round;
    f32 range;
};

// The lines of a spot's falloffs (FitFalloffLine), as its microprogram takes them.
struct SpotFalloffLines {
    SpotFalloffs intercepts;
    SpotFalloffs slopes;
};

// Works the planes of a spot's volume out from its frame.
static inline void UpdateSpotPlanes(Light* self)
{
    BuildFrustumSideNormals(&self->basis, self->planes, self->tangentX, self->tangentY);
    for (s32 i = 0; i < LIGHT_PLANE_SIDE_COUNT; i++) {
        self->planes[i].w = -Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(self->planes[i])));
    }
    Vec4& far = self->planes[LIGHT_PLANE_FAR];
    Vec4& near = self->planes[LIGHT_PLANE_NEAR];
    far = self->basis.r[0];
    far.w = -self->range.zeroAt - Vu0::ToFpuFloat(Vu0::Dot(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(far)));
    Vu0::Q(near) = Vu0::MulX(Vu0::Q(self->basis.r[0]), Vu0::ScalarInGpr(-1.0f));
    near.w = LIGHT_SPOT_NEAR_DISTANCE - Vu0::ToFloat(Vu0::Dot(Vu0::Vec::Of(self->worldPos), Vu0::Vec::Of(near)));
}

// Finds the brightest tone the light gives: one of some width and some level.
static inline void UpdateBrightestTone(Light* self)
{
    if (self->brightAngle > LIGHT_EPSILON && self->hsv.z > LIGHT_EPSILON) {
        self->brightestTone = LIGHT_TONE_BRIGHT;
    } else if (self->midAngle > LIGHT_EPSILON && self->midLevel > LIGHT_EPSILON) {
        self->brightestTone = LIGHT_TONE_MID;
    } else {
        self->brightestTone = LIGHT_TONE_DARK;
    }
}

// The lines of the three tones, each at its LightTone. The fourth of each is not set.
struct ToneLines {
    f32 slopes[4];
    f32 intercepts[4];
};

// Rebuilds the packet that lights a batch, and the spot's volume, after any change.
void RebuildLightPacket(Light* self)
{
    VifWriter writer;
    NoteStaticLightChange(self);
    UpdateBrightestTone(self);

    // The color at full strength; the bright tone's level carries its value.
    UsePacketBufferMemory(&writer, LIGHT_PACKET_CAPACITY, self->packet);
    Vec4 color;
    if (self->hsv.z > LIGHT_EPSILON) {
        ConvertHsv255ToRgb255(&self->hsv, &color);
        Vu0::Q(color) = Vu0::MulX(Vu0::Q(color), Vu0::Scalar(1.0f / self->hsv.z));
    } else {
        Vu0::Q(color) = Vu0::Zero();
    }
    WriteVifUnpack(&writer, VIF_UNPACK_V4_32, 1, &color, LIGHT_VU_COLOR);

    // The tones' lines, dark, middle and bright: the slopes, then the intercepts.
    ToneLines lines;
    FitLineThroughAngleSamples(self->brightAngle, 0.0f, 0.0f, self->hsv.z,
                               &lines.intercepts[LIGHT_TONE_BRIGHT], &lines.slopes[LIGHT_TONE_BRIGHT]);
    FitLineThroughAngleSamples(self->midAngle, 0.0f, 0.0f, self->midLevel,
                               &lines.intercepts[LIGHT_TONE_MID], &lines.slopes[LIGHT_TONE_MID]);
    FitLineThroughAngleSamples(360.0f - self->darkAngle, 0.0f, 360.0f, self->darkLevel,
                               &lines.intercepts[LIGHT_TONE_DARK], &lines.slopes[LIGHT_TONE_DARK]);
    WriteVifUnpack(&writer, VIF_UNPACK_V4_32, 2, &lines, LIGHT_VU_FALLOFF_LINES);

    switch (self->kind) {
    case LIGHT_KIND_DIRECTIONAL: {
        Vec4 dir;
        TransformDirectionBetweenFrames(self, NULL, &self->direction, &dir);
        WriteVifUnpack(&writer, VIF_UNPACK_V3_32, 1, &dir, LIGHT_VU_MODE_DATA);
        WriteVifMscal(&writer, g_directionalLightProgram);
        break;
    }
    case LIGHT_KIND_POINT: {
        f32 reciprocal[2];
        FitReciprocalThroughPoints(self->range.fullAt, 1.0f, self->range.zeroAt, 0.0f, &reciprocal[0], &reciprocal[1]);
        WriteVifUnpack(&writer, VIF_UNPACK_V2_32, 1, reciprocal, LIGHT_VU_MODE_DATA);
        WriteVifUnpack(&writer, VIF_UNPACK_V3_32, 1, &self->worldPos, LIGHT_VU_POINT_POSITION);
        WriteVifMscal(&writer, g_pointLightProgram);
        break;
    }
    case LIGHT_KIND_SPOT_SQUARE:
    case LIGHT_KIND_SPOT_ROUND: {
        Vec4 dir;
        Vec4 up;
        TransformDirectionBetweenFrames(self, NULL, &self->direction, &dir);
        // The frame's x points along the beam, away from the light.
        Vu0::Q(dir) = Vu0::Negate(Vu0::Q(dir));
        TransformDirectionBetweenFrames(self, NULL, &self->upVector, &up);
        BuildBasisFromXAndZHint(&dir, &up, &self->basis);
        UpdateSpotPlanes(self);
        Mat4A proj;
        Mat4A view;
        BuildProjectionMatrix(&proj, 1.0f / self->tangentX, 1.0f / self->tangentY, 0.0f, 0.0f,
                              LIGHT_SPOT_NEAR_DISTANCE, self->range.zeroAt);
        BuildViewProjectionMatrix(&self->worldPos, &self->basis, &proj, &view);
        // The packet takes the direction toward the light again.
        Vu0::Q(dir) = Vu0::MulX(Vu0::Q(dir), Vu0::ScalarInGpr(-1.0f));
        SpotFalloffLines falloffs;
        if (self->kind == LIGHT_KIND_SPOT_SQUARE) {
            FitFalloffLine(&self->squareFalloffX, &falloffs.intercepts.sideX, &falloffs.slopes.sideX);
            FitFalloffLine(&self->squareFalloffY, &falloffs.intercepts.sideY, &falloffs.slopes.sideY);
            falloffs.intercepts.round = 1.0f;
            falloffs.slopes.round = 0.0f;
        } else {
            falloffs.intercepts.sideX = 1.0f;
            falloffs.slopes.sideX = 0.0f;
            falloffs.intercepts.sideY = 1.0f;
            falloffs.slopes.sideY = 0.0f;
            FitFalloffLine(&self->roundFalloff, &falloffs.intercepts.round, &falloffs.slopes.round);
        }
        FitFalloffLine(&self->range, &falloffs.intercepts.range, &falloffs.slopes.range);
        WriteVifUnpack(&writer, VIF_UNPACK_V4_32, 2, &falloffs, LIGHT_VU_MODE_DATA);
        WriteVifUnpack(&writer, VIF_UNPACK_V3_32, 1, &dir, LIGHT_VU_SPOT_DIRECTION);
        WriteVifUnpack(&writer, VIF_UNPACK_V4_32, 4, &view, LIGHT_VU_SPOT_VIEW);
        WriteVifMscal(&writer, g_spotLightProgram);
        break;
    }
    }
    WriteVifFlushE(&writer);
    DetachPacketBuffer(&writer, &self->packetSize, NULL);
}

// Sets the light's kind. A directional light lights everything, so it never sleeps with its group.
void SetLightKind(Light* self, s32 kind)
{
    self->kind = kind;
    if (kind == LIGHT_KIND_DIRECTIONAL) {
        ForceGroupOn(self);
    } else {
        self->groupMode = PLACED_GROUP_MODE_NEAR_CAMERA;
    }
    RebuildLightPacket(self);
    UpdateLightAreaMask(self);
}

// Sets the light's color, given in HSV.
void SetLightColor(Light* self, Vec4* hsv)
{
    self->hsv = *hsv;
    RebuildLightPacket(self);
}

// Sets the middle tone's level.
void SetLightMidLevel(Light* self, f32 level)
{
    self->midLevel = level;
    RebuildLightPacket(self);
}

// Sets the dark tone's level.
void SetLightDarkLevel(Light* self, f32 level)
{
    self->darkLevel = level;
    RebuildLightPacket(self);
}

// Sets the bright tone's width.
void SetLightBrightAngle(Light* self, f32 angle)
{
    self->brightAngle = angle;
    RebuildLightPacket(self);
}

// Sets the middle tone's width.
void SetLightMidAngle(Light* self, f32 angle)
{
    self->midAngle = angle;
    RebuildLightPacket(self);
}

// Sets the dark tone's width.
void SetLightDarkAngle(Light* self, f32 angle)
{
    self->darkAngle = angle;
    RebuildLightPacket(self);
}

// Sets the direction the light shines in; it keeps the opposite, toward the light.
void SetLightDirection(Light* self, Vec4* dir)
{
    self->propertyDirection = *dir;
    u128 dirQ = Vu0::Q(*dir);
    f32 len = Vu0::ToFloat(Vu0::Length(dirQ));
    if (len > LIGHT_EPSILON) {
        Vu0::Q(self->direction) = Vu0::MulX(dirQ, Vu0::Scalar(-1.0f / len));
    } else {
        self->direction = g_unitZVector;
    }
    RebuildLightPacket(self);
    UpdateLightAreaMask(self);
}

// Sets whether the light moves or changes.
// Bug: a static light that turns dynamic stays in the parts' cached lighting too, which lights them twice.
void SetLightDynamic(Light* self, s32 dynamic)
{
    if (dynamic != self->dynamic) {
        self->dynamic = dynamic;
        RebuildLightPacket(self);
    }
}

// Sets the distances the light is full to and reaches zero at.
void SetLightRange(Light* self, LightFalloff* range)
{
    self->range = *range;
    RebuildLightPacket(self);
    UpdateLightAreaMask(self);
}

// Sets the spot's angle.
void SetLightOuterAngle(Light* self, f32 angle)
{
    self->outerAngle = angle;
    UpdateLightConeTangents(self);
    RebuildLightPacket(self);
    UpdateLightAreaMask(self);
}

// Sets the angle the spot is at full strength within.
void SetLightInnerAngle(Light* self, f32 angle)
{
    self->innerAngle = angle;
    UpdateLightConeTangents(self);
    RebuildLightPacket(self);
}

// Sets the vector that turns the square spot about its axis.
void SetLightUpVector(Light* self, Vec4* up)
{
    self->upVector = *up;
    RebuildLightPacket(self);
    UpdateLightAreaMask(self);
}

// Works the spot's tangents and falloffs out from its two angles.
// Bug: the round spot's falloff goes by the square of the distance from the axis, but fullAt gets the ratio's square
// root, not its square, so the light is at full strength well past the inner angle.
void UpdateLightConeTangents(Light* self)
{
    f32 outer = ClampBetween(self->outerAngle, 0.0f, LIGHT_SPOT_MAX_ANGLE);
    f32 inner = ClampBetween(self->innerAngle, 0.0f, outer);
    f32 outerTangent = Tangent(outer * HALF_RADIANS_PER_DEGREE);
    self->tangentY = outerTangent;
    self->tangentX = outerTangent;
    f32 innerTangent = Tangent(inner * HALF_RADIANS_PER_DEGREE);
    self->squareFalloffX.fullAt = innerTangent / self->tangentX;
    self->squareFalloffY.fullAt = innerTangent / self->tangentY;
    self->squareFalloffY.zeroAt = self->squareFalloffX.zeroAt = 1.0f;
    self->roundFalloff.fullAt = Fpu::Sqrt(self->squareFalloffX.fullAt);
    self->roundFalloff.zeroAt = 1.0f;
}

// Finds the visibility areas a dynamic light reaches: every one when directional, else those its range or a
// sphere around the spot's cone reaches into. The mask is unused.
void UpdateLightAreaMask(Light* self)
{
    if (self->dynamic == 0) {
        return;
    }
    switch (self->kind) {
    case LIGHT_KIND_DIRECTIONAL:
        self->areaMask = VISIBILITY_ALL_AREAS;
        break;
    case LIGHT_KIND_POINT:
        FindVisibilityAreasOfSphere(self->world->visibilityAreaTree, self->range.zeroAt, &self->worldPos, &self->areaMask);
        break;
    case LIGHT_KIND_SPOT_SQUARE:
    case LIGHT_KIND_SPOT_ROUND: {
        Vec4 middle;       // the sphere's center and the cone's rim, seen from the light, with z along its axis
        Vec4 rim;
        Vec4 offset;
        Vec4 center;
        Vu0::Q(middle) = Vu0::FromFloats(0.0f, 0.0f, self->range.zeroAt * 0.5f);
        f32 tangent = Tangent(self->outerAngle * HALF_RADIANS_PER_DEGREE);
        Vu0::Q(rim) = Vu0::FromFloats(tangent * self->range.zeroAt, 0.0f, self->range.zeroAt);
        Vu0::Q(offset) = Vu0::Sub(Vu0::Q(rim), Vu0::Q(middle));
        f32 radius = Vu0::ToFpuFloat(Vu0::Length(Vu0::Q(offset)));
        Vu0::Q(offset) = Vu0::MulX(Vu0::Q(self->axis), Vu0::Scalar(self->range.zeroAt * 0.5f));
        Vu0::Q(center) = Vu0::Add(Vu0::Q(self->worldPos), Vu0::Q(offset));
        FindVisibilityAreasOfSphere(self->world->visibilityAreaTree, radius, &center, &self->areaMask);
        break;
    }
    }
}

// Sets the levels of the middle and the dark tone together.
void SetLightMidAndDarkLevels(Light* self, f32 level)
{
    SetLightMidLevel(self, level);
    SetLightDarkLevel(self, level);
}

// The light's middle level property.
void GetLightMidLevel(Light* self, f32* level)
{
    *level = self->midLevel;
}

// Sets the light's color, given in RGB from 0 to 255.
void SetLightColorRgb(Light* self, Vec4* rgb)
{
    Vec4 hsv;
    ConvertRgb255ToHsv255(rgb, &hsv);
    SetLightColor(self, &hsv);
}

// The light's color in RGB, from 0 to 255.
void GetLightColorRgb(Light* self, Vec4* rgb)
{
    ConvertHsv255ToRgb255(&self->hsv, rgb);
}
