// SPDX-License-Identifier: CC0-1.0
// The placed objects' models: reading them from the level stream, building the VU1 packets of their
// strips and outlines, their bones, and drawing a part of one.
#include "common.h"
#include "oscillator.h"
#include "material.h"
#include "render_frame.h"
#include "game_clock.h"
#include "light.h"
#include "pose_source.h"
#include "placed_object.h"
#include "model_build.h"
#include "model_part.h"
#include "world.h"
#include "collider.h"
#include "packet_writer.h"
#include "ee_registers.h"
#include "portrait_window.h"
#include "shapes.h"
#include "word_copy.h"
#include "object_finder.h"
#include "functions/camera.h"
#include "functions/gif_writer.h"
#include "functions/placed_object_model.h"
#include "functions/two_bone_chain.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/packet_writer.h"
#include "functions/texture_projector.h"
#include "functions/texture_upload.h"
#include "functions/vif_writer.h"
#include "vif_unpack.h"
#include "functions/heap.h"
#include "functions/material.h"
#include "functions/material_animator.h"
#include "functions/buffered_stream.h"
#include "placed_model_parts.h"
#include "model_part_request.h"
#include "class_id.h"
#include "math_constants.h"
#include "gs_registers.h"
#include "vertex_batch.h"
#include "functions/object_finder.h"
#include "functions/light_groups.h"
#include "functions/game_clock.h"
#include "functions/memory_set.h"
#include "functions/render_frame.h"
#include "functions/world.h"
#include "vu_programs.h"
#include "libm.h"
#include "scalar_math.h"

// Moves a pointer into a packet of size bytes at start with the packet to its new place.
template <class T>
static inline void FixMovedPointer(T** p, u32 size, u8* start, u8* to)
{
    if (p) {
        u8*& v = *(u8**)p;
        if (v >= start && v < start + size) {
            v += to - start;
        }
    }
}

// A near-black.
ConstructedRgba g_defaultOutlineColor(0x80101010);
s32 g_unusedOutlineWord = 1; // unused
// By the number of bones a vertex is weighted to: the VIF UNPACK format of its weights, and the STMASK that fills
// the fields past them from the row register, which holds zeros.
s32 g_outlineWeightStmasks[] = { 0, 0x54545454, 0x50505050, 0x40404040, 0, 0 };
s32 g_outlineWeightFormats[] = { -1, VIF_UNPACK_S_32, VIF_UNPACK_V2_32, VIF_UNPACK_V3_32, VIF_UNPACK_V4_32, 0 };
s32 g_stripWeightStmasks[] = { 0, 0x54545454, 0x50505050, 0x40404040, 0, 0 };
s32 g_stripWeightFormats[] = { -1, VIF_UNPACK_S_32, VIF_UNPACK_V2_32, VIF_UNPACK_V3_32, VIF_UNPACK_V4_32, 0 };
s32 g_litStripWeightStmasks[] = { 0, 0x54545454, 0x50505050, 0x40404040, 0, 0 };
s32 g_litStripWeightFormats[] = { -1, VIF_UNPACK_S_32, VIF_UNPACK_V2_32, VIF_UNPACK_V3_32, VIF_UNPACK_V4_32 };
s32 g_vu1BufferBase = VU1_BUFFER_FIRST_BASE;

// The room a packet is built in before it is copied, in quadwords.
#define MODEL_PACKET_SCRATCH_QWORDS 1024
#define BONE_MATRIX_QWORDS 4

// An outline's packet in a batch buffer (quadword addresses, src/vu/particle_outline.vsm): its header, the GS
// state, the morph weight's index, the two buffers the edge program writes an edge's two lines to by
// turns, and the vertices.
#define OUTLINE_VU_HEADER_ADDR 0x16
#define OUTLINE_VU_STATE_ADDR 0x18
#define OUTLINE_VU_MORPH_INDEX_ADDR 0x1D
#define OUTLINE_VU_FIRST_LINES_ADDR 0x1B
#define OUTLINE_VU_SECOND_LINES_ADDR 0x23
#define OUTLINE_VU_VERTICES_ADDR 0x2B
#define OUTLINE_LINE_QWORDS 4
#define MODEL_ALPHA_HALF 0x40

// Lists the animators of a model's parts.
void CollectModelAnimators(PlacedObjectModel* model)
{
    model->animators = (MaterialAnimator**)AllocateFrontMemory(model->animatorCount * sizeof(MaterialAnimator*));
    s32 found = 0;
    for (s32 i = 0; i < model->partCount; i++) {
        MaterialAnimator* animator = model->parts[i].animator;
        if (animator) {
            model->animators[found++] = animator;
        }
    }
}

// Reads an object's model from the level stream and builds its packets. A part starts with
// ModelPartReadFlag bits, which say what else is there; a part may be a copy of an earlier one at
// another place.
void ReadPlacedObjectModel(PlacedObjectModel* self, BufferedStream* stream, PlacedObject* owner)
{
    self->animatorCount = 0;
    s32 defaultSkinned = ReadStreamU8(stream);
    s32 unusedByte = ReadStreamU8(stream);
    self->boneCount = ReadStreamU8(stream);
    self->bones = (ModelBone*)AllocateZeroedFrontMemory(self->boneCount * sizeof(ModelBone));
    self->boneIds = (s32*)AllocateZeroedFrontMemory(self->boneCount * sizeof(s32));
    for (s32 n = 0; n < self->boneCount; n++) {
        self->boneIds[n] = ReadStreamS16(stream);
    }
    self->morphWeightCount = ReadStreamU8(stream);
    self->morphWeights = (f32*)AllocateZeroedFrontMemory(self->morphWeightCount * sizeof(f32));
    ReadStreamBytes(stream, self->morphWeightCount * sizeof(f32), self->morphWeights);
    self->defaultMorphWeights = (f32*)CopyToFrontMemory(self->morphWeightCount * sizeof(f32), self->morphWeights);
    self->partCount = ReadStreamU16(stream);
    self->parts = (ModelPart*)AllocateZeroedFrontMemory(self->partCount * sizeof(ModelPart));
    self->partStates = (ModelPartState*)AllocateZeroedFrontMemory(self->partCount * sizeof(ModelPartState));
    for (s32 i = 0; i < self->partCount; i++) {
        ModelPart* part = &self->parts[i];
        ModelPartState* state = &self->partStates[i];
        s32 j;
        s32 packetIndex;
        s32 flags = ReadStreamU16(stream);
        if (flags & MODEL_PART_COPIES_PART) {
            s32 sourceIndex = ReadStreamS16(stream);
            *part = self->parts[sourceIndex];
            *state = self->partStates[sourceIndex];
            part->matrix = (Mat4A*)AllocateFrontMemory(sizeof(Mat4A));
            ReadStreamMatrix4(stream, part->matrix);
        } else {
            part->outerFadeDistance = DEFAULT_OUTER_FADE_DISTANCE;
            part->innerFadeDistance = DEFAULT_INNER_FADE_DISTANCE;
            part->sortDepth = MODEL_PART_SORT_BY_DISTANCE;
            part->fogStrength = 1.0f;
            part->radiusScale = 1.0f;
            part->skinned = defaultSkinned;
            state->fade = 1.0f;
        }
        if (flags & MODEL_PART_HAS_AREA_MASK) {
            state->areaMask = ReadStreamU32(stream);
        }
        if (flags & MODEL_PART_HAS_RADIUS_SCALE) {
            part->radiusScale = ReadStreamFloat(stream);
        }
        if (flags & MODEL_PART_HAS_SORT_DEPTH) {
            f32 depth = ReadStreamFloat(stream);
            if (depth == F32_MAX) {
                part->sortDepth = MODEL_PART_SORT_BY_DISTANCE;
            } else {
                part->sortDepth = depth * fabsf(depth);
            }
        }
        if (flags & MODEL_PART_HAS_FOG_STRENGTH) {
            part->fogStrength = ReadStreamFloat(stream);
        }
        if (flags & MODEL_PART_HAS_OUTER_FADE) {
            part->outerFadeDistance = ReadStreamFloat(stream);
            if (part->outerFadeDistance == FADE_DISTANCE_UNSET) {
                part->outerFadeDistance = DEFAULT_OUTER_FADE_DISTANCE;
            }
        }
        if (flags & MODEL_PART_HAS_INNER_FADE) {
            part->innerFadeDistance = ReadStreamFloat(stream);
            if (part->innerFadeDistance == FADE_DISTANCE_UNSET) {
                part->innerFadeDistance = DEFAULT_INNER_FADE_DISTANCE;
            }
        }
        part->innerFadeDistance = MinF(part->outerFadeDistance, part->innerFadeDistance);
        if (flags & MODEL_PART_HAS_ANIMATOR) {
            part->animator = ReadAnimator(stream);
            self->animatorCount++;
        }
        if (flags & MODEL_PART_HAS_ANGLE_FADE) {
            part->angleFade = (ModelPartAngleFade*)AllocateFrontMemory(sizeof(ModelPartAngleFade));
            ReadStreamVector3(stream, &part->angleFade->axis);
            ReadStreamVector4(stream, &part->angleFade->cubic);
        } else {
            part->angleFade = NULL;
        }
        if (flags & MODEL_PART_IS_OSCILLATED) {
            OscillatedPart* oscillated = (OscillatedPart*)AllocateZeroedFrontMemory(sizeof(OscillatedPart));
            oscillated->object = owner;
            oscillated->part = part;
            oscillated->oscillatorId = ReadStreamS16(stream);
            oscillated->weightMode = ReadStreamS8(stream);
            if (oscillated->weightMode != OSC_WEIGHT_MODE_NONE) {
                oscillated->endDistance = ReadStreamFloat(stream);
                oscillated->endWeight = ReadStreamFloat(stream);
                oscillated->startDistance = ReadStreamFloat(stream);
                oscillated->startWeight = ReadStreamFloat(stream);
                ReadStreamMatrix4(stream, &oscillated->frame);
            }
            oscillated->frameCount = ReadStreamU8(stream);
            oscillated->movesPositions = ReadStreamU8(stream);
            oscillated->movesTexCoords = ReadStreamU8(stream);
            part->oscillated = oscillated;
            oscillated->next = self->oscillatedParts;
            self->oscillatedParts = oscillated;
        } else {
            part->oscillated = NULL;
        }
        ReadStreamVector3(stream, &part->pos);
        part->radius = ReadStreamFloat(stream);
        ReadStreamS16(stream); // unused
        part->cameraFacing = ReadStreamU8(stream);
        part->drawGroup = ReadStreamU8(stream);
        part->flags = ReadStreamU8(stream);
        ComputeCameraFogTerms(g_camera, part->fogTerms, part->fogStrength);
        if (flags & MODEL_PART_COPIES_PART) {
            CopyModelPart(self, part, state);
        } else {
            packetIndex = 0;
            part->stripCount = ReadStreamU16(stream);
            part->strips = (ModelStrip*)AllocateZeroedFrontMemory(part->stripCount * sizeof(ModelStrip));
            state->strips = (StripDrawCache*)AllocateZeroedFrontMemory(part->stripCount * sizeof(StripDrawCache));
            for (j = 0; j < part->stripCount; j++) {
                ModelStrip* strip = &part->strips[j];
                StripDrawCache* stripCache = &state->strips[j];
                Vec3* positions;
                Vec3* normals;
                u8 (*tints)[4];
                MeshUv* uvs;
                s32 vertexCount;
                VertexRefs* refs;
                MorphTargetIndices* morphTargets;
                Vec3* morphPositions;
                PushBackMemoryMark();
                ReadStreamVector3(stream, &strip->pos);
                strip->radius = ReadStreamFloat(stream);
                s32 positionCount = ReadStreamU8(stream);
                s32 normalCount = ReadStreamU8(stream);
                s32 tintCount = ReadStreamU8(stream);
                s32 uvCount = ReadStreamU8(stream);
                vertexCount = ReadStreamU8(stream);
                AlignStreamPosition(stream, 4);
                positions = (Vec3*)AllocateBackMemory(positionCount * sizeof(Vec3));
                ReadStreamBytes(stream, positionCount * sizeof(Vec3), positions);
                normals = (Vec3*)AllocateBackMemory(normalCount * sizeof(Vec3));
                ReadStreamBytes(stream, normalCount * sizeof(Vec3), normals);
                tints = (u8 (*)[4])AllocateBackMemory(tintCount * sizeof(*tints));
                ReadStreamBytes(stream, tintCount * sizeof(*tints), tints);
                uvs = (MeshUv*)AllocateBackMemory(uvCount * sizeof(MeshUv));
                ReadStreamBytes(stream, uvCount * sizeof(MeshUv), uvs);
                refs = (VertexRefs*)AllocateBackMemory(vertexCount * sizeof(VertexRefs));
                ReadStreamBytes(stream, vertexCount * sizeof(VertexRefs), refs);
                Material* material = &g_materials[ReadStreamU16(stream)];
                strip->material = material;
                strip->litScale = ReadStreamU8(stream);
                strip->boneCount = ReadStreamU8(stream);
                for (s32 n = 0; n < strip->boneCount; n++) {
                    strip->bones[n] = ReadStreamU8(stream);
                }
                s32 size = strip->boneCount * positionCount * sizeof(f32);
                f32* weights = (f32*)AllocateBackMemory(size);
                ReadStreamBytes(stream, size, weights);
                Vec3* morphNormals;
                if (self->morphWeightCount) {
                    s32 morphPositionCount = ReadStreamU16(stream);
                    morphPositions = (Vec3*)AllocateBackMemory(morphPositionCount * sizeof(Vec3));
                    ReadStreamBytes(stream, morphPositionCount * sizeof(Vec3), morphPositions);
                    s32 morphNormalCount = ReadStreamU16(stream);
                    morphNormals = (Vec3*)AllocateBackMemory(morphNormalCount * sizeof(Vec3));
                    ReadStreamBytes(stream, morphNormalCount * sizeof(Vec3), morphNormals);
                    morphTargets = (MorphTargetIndices*)AllocateBackMemory(self->morphWeightCount * sizeof(MorphTargetIndices));
                    for (s32 weight = 0; weight < self->morphWeightCount; weight++) {
                        morphTargets[weight].pos = (u16*)AllocateBackMemory(vertexCount * sizeof(u16));
                        ReadStreamBytes(stream, vertexCount * sizeof(u16), morphTargets[weight].pos);
                        morphTargets[weight].nrm = (u16*)AllocateBackMemory(vertexCount * sizeof(u16));
                        ReadStreamBytes(stream, vertexCount * sizeof(u16), morphTargets[weight].nrm);
                    }
                }
                VifWriter packets[STRIP_PACKET_COUNT];
                s32 firstCopy = g_packetCopyCount;
                for (s32 n = 0; n < STRIP_PACKET_COUNT; n++) {
                    AllocateBackPacketBuffer(&packets[n], MODEL_PACKET_SCRATCH_QWORDS);
                }
                StripOutputs outputs;
                MaterialAnimator* anim = part->animator;
                if (anim && anim->methods->getOutputs) {
                    anim->methods->getOutputs(anim, &outputs, self, part, strip);
                }
                switch (material->kind) {
                case MATERIAL_KIND_UNLIT:
                case MATERIAL_KIND_VOLUME:
                case MATERIAL_KIND_RENDER_TO_TEXTURE:
                case MATERIAL_KIND_SKY:
                case MATERIAL_KIND_OVERLAY:
                case MATERIAL_KIND_WARP_PAGE:
                case MATERIAL_KIND_DEST_ALPHA_MASK:
                case MATERIAL_KIND_DEST_ALPHA_BLEND:
                    BuildStripMeshPacket(self, part, packetIndex++, strip, material, positions, normals, tints, uvs,
                                         vertexCount, refs, morphTargets, morphPositions, morphNormals, weights, packets,
                                         &outputs);
                    break;
                case MATERIAL_KIND_LIT:
                    BuildLitStripMeshPacket(self, part, unusedByte, packetIndex++, strip, material, positions, normals,
                                            tints, uvs, vertexCount, refs, morphTargets, morphPositions, morphNormals,
                                            weights, packets, &outputs);
                    break;
                }
                u8* starts[STRIP_PACKET_COUNT];
                for (s32 n = 0; n < STRIP_PACKET_COUNT; n++) {
                    if (packets[n].cur != packets[n].begin) {
                        DetachPacketBufferCopy(&packets[n], &strip->qwc[n], &starts[n], &strip->packets[n], PACKET_MEMORY_MODEL);
                        RebasePacketCopies(firstCopy, strip->qwc[n] * 16, starts[n], strip->packets[n]);
                        FixMovedPointer(outputs.points, strip->qwc[n] * 16, starts[n], strip->packets[n]);
                        FixMovedPointer(outputs.coords, strip->qwc[n] * 16, starts[n], strip->packets[n]);
                        if (strip->oscillation) {
                            StripOscillation* oscillation = strip->oscillation;
                            FixMovedPointer(&oscillation->positions, strip->qwc[n] * 16, starts[n], strip->packets[n]);
                            for (s32 slot = 0; slot < part->oscillated->frameCount; slot++) {
                                FixMovedPointer(&oscillation->positionFrameTags[slot], strip->qwc[n] * 16, starts[n],
                                                strip->packets[n]);
                                FixMovedPointer(&oscillation->texCoordFrameTags[slot], strip->qwc[n] * 16, starts[n],
                                                strip->packets[n]);
                                FixMovedPointer(&oscillation->vertexTerms[slot], strip->qwc[n] * 16, starts[n],
                                                strip->packets[n]);
                            }
                        }
                    }
                }
                strip->unpack = (StripUnpackHeader*)((u8*)strip->unpack +
                                                    (strip->packets[STRIP_PACKET_POSITIONS] - starts[STRIP_PACKET_POSITIONS]));
                BuildStripLightingPackets(part, strip, stripCache);
                PopBackMemoryMark();
            }
            part->outlineCount = ReadStreamU16(stream);
            part->outlines = (ModelOutline*)AllocateZeroedFrontMemory(part->outlineCount * sizeof(ModelOutline));
            for (s32 outlineIndex = 0; outlineIndex < part->outlineCount; outlineIndex++) {
                ModelOutline* outline = &part->outlines[outlineIndex];
                Vec3* positions;
                MorphTargetIndices* morphTargets;
                Vec3* morphPositions;
                PushBackMemoryMark();
                s32 positionCount = ReadStreamU8(stream);
                positions = (Vec3*)AllocateBackMemory(positionCount * sizeof(Vec3));
                ReadStreamBytes(stream, positionCount * sizeof(Vec3), positions);
                s32 edgeCount = ReadStreamU8(stream);
                OutlineEdge* edges = (OutlineEdge*)AllocateBackMemory(edgeCount * sizeof(OutlineEdge));
                ReadStreamBytes(stream, edgeCount * sizeof(OutlineEdge), edges);
                outline->boneCount = ReadStreamU8(stream);
                for (s32 n = 0; n < outline->boneCount; n++) {
                    outline->bones[n] = ReadStreamU8(stream);
                }
                s32 size = outline->boneCount * positionCount * sizeof(f32);
                f32* weights = (f32*)AllocateBackMemory(size);
                ReadStreamBytes(stream, size, weights);
                if (self->morphWeightCount) {
                    s32 morphPositionCount = ReadStreamU16(stream);
                    morphPositions = (Vec3*)AllocateBackMemory(morphPositionCount * sizeof(Vec3));
                    ReadStreamBytes(stream, morphPositionCount * sizeof(Vec3), morphPositions);
                    morphTargets = (MorphTargetIndices*)AllocateBackMemory(self->morphWeightCount * sizeof(MorphTargetIndices));
                    for (s32 weight = 0; weight < self->morphWeightCount; weight++) {
                        morphTargets[weight].pos = (u16*)AllocateBackMemory(positionCount * sizeof(u16));
                        ReadStreamBytes(stream, positionCount * sizeof(u16), morphTargets[weight].pos);
                        morphTargets[weight].nrm = NULL;
                    }
                }
                VifWriter packet;
                s32 firstCopy = g_packetCopyCount;
                AllocateBackPacketBuffer(&packet, self->morphWeightCount * 128 + MODEL_PACKET_SCRATCH_QWORDS);
                BuildOutlinePacket(self, packetIndex++, outline, positionCount, positions, edgeCount, edges, morphTargets,
                                   morphPositions, weights, &packet);
                u8* start;
                DetachPacketBufferCopy(&packet, &outline->qwc, &start, &outline->packet, PACKET_MEMORY_MODEL);
                RebasePacketCopies(firstCopy, outline->qwc * 16, start, outline->packet);
                outline->unpack = (OutlineUnpackHeader*)((u8*)outline->unpack + (outline->packet - start));
                PopBackMemoryMark();
            }
        }
    }
    CollectModelAnimators(self);
}

// Starts the microprogram that readies a strip's batch: the part's first one combines the part's
// transform with the camera, the second takes both from the other VU1 buffer; from then on both buffers
// have them.
void WriteStripPrologueMscal(s32 batchIndex, VifWriter* writer)
{
    switch (batchIndex) {
    case 0:
        WriteVifMscal(writer, g_batchTransformProgram);
        break;
    case 1:
        WriteVifMscal(writer, g_batchHeaderCopyProgram);
        break;
    }
}

// The same for an outline.
void WriteOutlinePrologueMscal(s32 batchIndex, VifWriter* writer)
{
    switch (batchIndex) {
    case 0:
        WriteVifMscal(writer, g_outlineTransformProgram);
        break;
    case 1:
        WriteVifMscal(writer, g_outlineHeaderCopyProgram);
        break;
    }
}

// A value of the GS register RGBAQ, with Q 1.0.
static inline u64 PackRgbaq(u8 a, u8 r, u8 g, u8 b)
{
    return (u64)r | ((u64)g << 8) | ((u64)b << 16) | ((u64)a << 24) | (1ULL << 32);
}

// Sets the row register to zeros.
static inline void WriteZeroStrow(VifWriter* writer)
{
    u32 zeros[4];
    FillMemory(zeros, 0, sizeof(zeros));
    WriteVifStrow(writer, zeros);
}

// Builds the packet of an outline, the ink line drawn along the part's silhouette
// (src/vu/particle_outline.vsm). The microprogram draws each edge between a face toward the camera and one away
// twice: blended and antialiased where it is in front, then depth only.
void BuildOutlinePacket(PlacedObjectModel* self, s32 batchIndex, ModelOutline* outline, s32 vertexCount, Vec3* positions,
                        s32 edgeCount, OutlineEdge* edges, MorphTargetIndices* morphTargets, Vec3* morphPositions,
                        f32* weights, VifWriter* writer)
{
    s32 offset = OUTLINE_VU_VERTICES_ADDR;
    ReserveVifUnpack(writer, VIF_UNPACK_V4_16, 2, OUTLINE_VU_HEADER_ADDR, NULL, &outline->unpack);
    FillMemory(outline->unpack, 0, sizeof(OutlineUnpackHeader));
    // The state packet: normal blending, then the color, whose quadword the copy leaves out.
    GifWriter gif;
    AllocateBackPacketBuffer(&gif, 8);
    BeginGifTag(&gif, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&gif, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRegisterWrite(&gif, GS_RGBAQ, PackRgbaq(g_defaultOutlineColor.a, g_defaultOutlineColor.r, g_defaultOutlineColor.g,
                                                  g_defaultOutlineColor.b));
    gif.Close(1);
    WriteVifUnpack(writer, VIF_UNPACK_V4_32, 2, gif.begin, OUTLINE_VU_STATE_ADDR);
    RewindPacketBuffer(&gif);
    // An edge's two lines: antialiased and blended, then depth only; the edge program fills in
    // their vertices.
    BeginGifTag(&gif, GS_PRIM_LINE | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&gif, GS_TEST_1, GS_TEST(0, GS_ATEST_NEVER, 0, GS_AFAIL_KEEP, 0, 0, 1, GS_ZTEST_GREATER));
    AddGifXyzfEntry(&gif, 0, 0, 0, 0);
    AddGifXyzfEntry(&gif, 0, 0, 0, 0);
    gif.Close(0);
    BeginGifTag(&gif, GS_PRIM_LINE, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&gif, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_DEPTH_ONLY, 0, 0, 1, GS_ZTEST_GREATER));
    AddGifXyzfEntry(&gif, 0, 0, 0, 0);
    AddGifXyzfEntry(&gif, 0, 0, 0, 0);
    gif.Close(1);
    // The tag and TEST_1 write of each line, once for each of the two buffers.
    WriteVifUnpack(writer, VIF_UNPACK_V4_32, 2, gif.begin, OUTLINE_VU_FIRST_LINES_ADDR);
    WriteVifUnpack(writer, VIF_UNPACK_V4_32, 2, (gif.begin + OUTLINE_LINE_QWORDS * 16),
                   OUTLINE_VU_FIRST_LINES_ADDR + OUTLINE_LINE_QWORDS);
    WriteVifUnpack(writer, VIF_UNPACK_V4_32, 2, gif.begin, OUTLINE_VU_SECOND_LINES_ADDR);
    WriteVifUnpack(writer, VIF_UNPACK_V4_32, 2, (gif.begin + OUTLINE_LINE_QWORDS * 16),
                   OUTLINE_VU_SECOND_LINES_ADDR + OUTLINE_LINE_QWORDS);

    outline->unpack->vertices = offset;
    offset += vertexCount;
    outline->unpack->verticesEnd = offset;
    WriteVifUnpack(writer, VIF_UNPACK_V3_32, vertexCount, positions, outline->unpack->vertices);
    if (outline->boneCount > 0) {
        outline->unpack->boneMatrices = offset;
        offset += outline->boneCount * BONE_MATRIX_QWORDS;
        outline->unpack->weights = offset;
        offset += vertexCount;
        WriteZeroStrow(writer);
        WriteVifStmask(writer, g_outlineWeightStmasks[outline->boneCount]);
        WriteVifUnpack(writer, g_outlineWeightFormats[outline->boneCount], vertexCount, weights, outline->unpack->weights);
        WriteVifStmask(writer, 0);
    }
    s32 edgesEnd = offset + edgeCount;
    if (self->morphWeightCount != 0) {
        outline->unpack->weights = offset;
        outline->unpack->morphDeltas = self->morphWeightCount + offset;
        for (s32 i = 0; i < self->morphWeightCount; i++) {
            WriteVifUnpack(writer, VIF_UNPACK_S_32, 1, &i, OUTLINE_VU_MORPH_INDEX_ADDR);
            Vec3* deltas;
            ReserveVifUnpack(writer, VIF_UNPACK_V3_32, vertexCount, outline->unpack->morphDeltas, NULL, &deltas);
            u16* targetIndices = morphTargets[i].pos;
            for (s32 k = 0; k < vertexCount; k++) {
                Vec3* target = &morphPositions[targetIndices[k]];
                deltas[k].x = target->x - positions[k].x;
                deltas[k].y = target->y - positions[k].y;
                deltas[k].z = target->z - positions[k].z;
            }
            WriteVifMscal(writer, g_outlineMorphProgram);
            WriteVifFlushE(writer);
        }
    }
    outline->unpack->edges = offset;
    outline->unpack->edgesEnd = edgesEnd;
    WriteVifUnpack(writer, VIF_UNPACK_V4_8, edgeCount, edges, outline->unpack->edges);
    WriteOutlinePrologueMscal(batchIndex, writer);
    WriteVifMscal(writer, g_outlineEdgeProgram);
    WriteVifMscal(writer, g_outlineEndProgram);
}

// The product of a material's color channel and a tint's (0 to 255 each), halved as the GS takes 0x80 for full.
static inline u8 TintHalved(s32 color, s32 tint)
{
    return (color * tint + 256) / (2 * 255);
}

// Builds the packet of an unlit strip: its header, the vertices, the bones' weights, the morph targets'
// displacements, the oscillator's frames, and the microprograms that take them in turn.
void BuildStripMeshPacket(PlacedObjectModel* self, ModelPart* part, s32 batchIndex, ModelStrip* strip, Material* material,
                          Vec3* positions, Vec3* normals, u8 (*tints)[4], MeshUv* uvs, s32 vertexCount, VertexRefs* refs,
                          MorphTargetIndices* morphTargets, Vec3* morphPositions, Vec3* morphNormals, f32* weights,
                          VifWriter* writer, StripOutputs* outputs)
{
    s32 offset;
    s32 tinted;

    // The packet of an oscillated part is a DMA chain of its own, as the oscillator's frames are sent by reference.
    if (part->oscillated) {
        BeginDmaTag(writer);
    }
    // The header the microprograms read: where each block of the batch starts in VU memory.
    ReserveVifUnpack(writer, VIF_UNPACK_V4_16, 3, VERTEX_PACKET_HEADER_ADDR, NULL, &strip->unpack);
    offset = VERTEX_PACKET_ARRAYS_ADDR;
    FillMemory(strip->unpack, 0, sizeof(StripUnpackHeader));
    strip->unpack->arrayStride = VERTEX_PACKET_UNLIT_STRIDE;
    strip->unpack->arrayOffset = offset;
    offset += vertexCount * VERTEX_PACKET_UNLIT_STRIDE;
    strip->unpack->arraysEnd = offset;
    // The microprograms by the kind of material, and whether it has UVs and per-vertex tints.
    s32 hasUv;
    void* projectProgram;
    void* finishProgram;
    switch (material->kind) {
    case MATERIAL_KIND_UNLIT:
    case MATERIAL_KIND_RENDER_TO_TEXTURE:
    case MATERIAL_KIND_SKY:
    case MATERIAL_KIND_OVERLAY:
    case MATERIAL_KIND_WARP_PAGE:
    case MATERIAL_KIND_DEST_ALPHA_BLEND:
        finishProgram = g_unlitBatchFinishProgram;
        projectProgram = g_unlitBatchProjectProgram;
        tinted = 1;
        hasUv = 1;
        break;
    case MATERIAL_KIND_VOLUME:
        finishProgram = g_unlitFourPassBatchFinishProgram;
        projectProgram = g_unlitFourPassBatchProjectProgram;
        hasUv = material->flags & MATERIAL_FLAG_TEXTURED;
        tinted = hasUv;
        break;
    case MATERIAL_KIND_DEST_ALPHA_MASK:
        finishProgram = g_unlitBatchFinishProgram;
        projectProgram = g_unlitBatchProjectProgram;
        hasUv = 0;
        tinted = 1;
        break;
    }
    u8* outColors = NULL;
    f32* outTexCoords = NULL;
    // Each vertex is three quadwords (UV, color, position), written interleaved.
    WriteVifStcycl(writer, 1, VERTEX_PACKET_UNLIT_STRIDE);
    if (hasUv) {
        ReserveVifUnpack(writer, VIF_UNPACK_V3_32, vertexCount, strip->unpack->arrayOffset, NULL, &outTexCoords);
    }
    f32* outPositions;
    ReserveVifUnpack(writer, VIF_UNPACK_V4_32, vertexCount, strip->unpack->arrayOffset + 2, NULL, &outPositions);
    WriteVifStcycl(writer, 1, 1);
    if (outputs->count) {
        *outputs->count = vertexCount;
    }
    if (outputs->points) {
        *outputs->points = (StripPoint*)outPositions;
    }
    if (outputs->coords) {
        *outputs->coords = (StripCoord*)outTexCoords;
    }
    if (part->oscillated) {
        StripOscillation* oscillation = (StripOscillation*)AllocateZeroedFrontMemory(sizeof(StripOscillation));
        strip->oscillation = oscillation;
        oscillation->positions = (Vec4*)outPositions;
    }
    // The UVs (0 for none), and the positions with the fog term in w, which also says whether the vertex
    // draws a triangle.
    s32 i;
    VertexRefs* ref;
    for (i = 0; i < vertexCount; i++) {
        ref = &refs[i];
        if (hasUv) {
            if (ref->uv == VERTEX_REF_NONE) {
                outTexCoords[0] = outTexCoords[1] = 0.0f;
            } else {
                outTexCoords[0] = uvs[ref->uv].u;
                outTexCoords[1] = uvs[ref->uv].v;
            }
            outTexCoords[2] = 1.0f;
            outTexCoords += 3;
        }
        *(Vec3*)outPositions = positions[ref->pos];
        if (ref->flags >> VERTEX_REF_STRIP_START_SHIFT) {
            outPositions[3] = part->fogTerms[0] + VERTEX_W_NOT_DRAWN;
        } else {
            outPositions[3] = part->fogTerms[0] + VERTEX_W_DRAWN;
        }
        outPositions += 4;
    }
    // The cursor that animates the material: that of the part's animator, or else of the material's own. The
    // texture coordinate offsets it scrolls are added first.
    MaterialCursor* cursor = NULL;
    if (part->animator) {
        cursor = part->animator->methods->findCursor(part->animator, material);
    }
    if (!cursor && material->animator) {
        cursor = material->animator->methods->findCursor(material->animator, material);
    }
    WriteStripPrologueMscal(batchIndex, writer);
    if (cursor && (cursor->flags & MATERIAL_CURSOR_COORDS)) {
        s32 coordsSize;
        u8* coords;
        ReserveVifUnpack(writer, VIF_UNPACK_V2_32, 1, VERTEX_PACKET_PASS_PARAMS_ADDR, &coordsSize, &coords);
        AddTexCoordOffsetCopy(coords, coordsSize, cursor);
        WriteVifMscal(writer, g_texCoordOffsetProgram);
    }
    // Skinning: each vertex's bone weights.
    if (strip->boneCount > 0) {
        strip->unpack->boneMatrices = offset;
        offset += strip->boneCount * BONE_MATRIX_QWORDS;
        strip->unpack->weights = offset;
        offset += vertexCount;
        WriteZeroStrow(writer);
        WriteVifStmask(writer, g_stripWeightStmasks[strip->boneCount]);
        f32* outWeights;
        ReserveVifUnpack(writer, g_stripWeightFormats[strip->boneCount], vertexCount, strip->unpack->weights, NULL, &outWeights);
        WriteVifStmask(writer, 0);
        for (i = 0; i < vertexCount; i++) {
            ref = &refs[i];
            for (s32 j = 0; j < strip->boneCount; j++) {
                *outWeights++ = weights[ref->pos * strip->boneCount + j];
            }
        }
        WriteVifMscal(writer, g_skinWeightProgram);
    }
    // Morph targets: each target's position deltas from the base mesh.
    if (self->morphWeightCount != 0) {
        strip->unpack->weights = offset;
        offset += self->morphWeightCount;
        strip->unpack->vertexScratch = offset;
        for (s32 k = 0; k < self->morphWeightCount; k++) {
            if (k > 0) {
                WriteVifFlushE(writer);
            }
            WriteVifUnpack(writer, VIF_UNPACK_S_32, 1, &k, VERTEX_PACKET_PASS_PARAMS_ADDR);
            Vec3* deltas;
            ReserveVifUnpack(writer, VIF_UNPACK_V3_32, vertexCount, strip->unpack->vertexScratch, NULL, &deltas);
            u16* targetIndices = morphTargets[k].pos;
            for (i = 0; i < vertexCount; i++) {
                ref = &refs[i];
                Vec3* target = &morphPositions[targetIndices[i]];
                deltas[i].x = target->x - positions[ref->pos].x;
                deltas[i].y = target->y - positions[ref->pos].y;
                deltas[i].z = target->z - positions[ref->pos].z;
            }
            WriteVifMscal(writer, g_positionMorphProgram);
        }
    }
    // The oscillator's frames, whose addresses are filled in every frame.
    if (strip->oscillation) {
        StripOscillation* oscillation = strip->oscillation;
        for (s32 frame = 0; frame < part->oscillated->frameCount; frame++) {
            ReserveVifUnpack(writer, VIF_UNPACK_V4_32, vertexCount, offset, NULL, &oscillation->vertexTerms[frame]);
            if (part->oscillated->movesTexCoords) {
                WriteVifUnpackRef(writer, VIF_UNPACK_V4_32, 4, NULL, VERTEX_PACKET_PASS_PARAMS_ADDR,
                                  &oscillation->texCoordFrameTags[frame]);
                WriteVifMscal(writer, g_texCoordOscillationProgram);
                WriteVifFlushE(writer);
            }
            if (part->oscillated->movesPositions) {
                WriteVifUnpackRef(writer, VIF_UNPACK_V4_32, 4, NULL, VERTEX_PACKET_PASS_PARAMS_ADDR,
                                  &oscillation->positionFrameTags[frame]);
                WriteVifMscal(writer, g_unlitPositionOscillationProgram);
                WriteVifFlushE(writer);
            }
        }
        strip->unpack->weights = offset;
        offset += vertexCount;
    }
    WriteVifMscal(writer, projectProgram);
    // The colors: the material's, times the vertex's tint where it has one, halved.
    if (tinted) {
        WriteVifStcycl(writer, 1, VERTEX_PACKET_UNLIT_STRIDE);
        ReserveVifUnpack(writer, VIF_UNPACK_V4_8, vertexCount, strip->unpack->arrayOffset + 1, NULL, &outColors);
        WriteVifStcycl(writer, 1, 1);
        for (i = 0; i < vertexCount; i++) {
            ref = &refs[i];
            s32 j;
            if ((ref->flags & VERTEX_REF_TINT_MASK) == VERTEX_REF_NO_TINT) {
                for (j = 0; j < 4; j++) {
                    outColors[j] = (material->color[j] + 1) >> 1;
                }
            } else {
                for (j = 0; j < 4; j++) {
                    outColors[j] = TintHalved(material->color[j], tints[ref->flags & VERTEX_REF_TINT_MASK][j]);
                }
            }
            outColors += 4;
        }
    }
    // The GS packets of the material's passes, then the program that sends the batch with each.
    for (s32 pass = 0; pass < material->passCount; pass++) {
        MaterialPass* source = &material->passes[pass];
        s32 frameSize;
        u8* frameData;
        ReserveVifUnpack(writer, VIF_UNPACK_V4_32, source->frameQuadwords, offset, &frameSize, &frameData);
        AddMaterialPassCopy(material, source, frameData, frameSize, vertexCount, cursor);
        strip->unpack->frameOffsets[pass] = offset;
        offset += source->frameQuadwords;
    }
    WriteVifMscalf(writer, finishProgram);
    if (part->oscillated) {
        CloseDmaTag(writer);
        AddDmaReturnTag(writer);
    }
}

// Builds the packets of a lit strip (StripPacket), and marks its part lit.
void BuildLitStripMeshPacket(PlacedObjectModel* self, ModelPart* part, s32 unusedByte, s32 batchIndex, ModelStrip* strip,
                             Material* material, Vec3* positions, Vec3* normals, u8 (*tints)[4], MeshUv* uvs,
                             s32 vertexCount, VertexRefs* refs, MorphTargetIndices* morphTargets, Vec3* morphPositions,
                             Vec3* morphNormals, f32* weights, VifWriter* packets, StripOutputs* outputs)
{
    // An oscillated part's third packet is a DMA chain of its own, as the oscillator's frames are sent by reference.
    if (part->oscillated) {
        BeginDmaTag(&packets[STRIP_PACKET_TEXTURES]);
    }
    part->lit = 1;
    // The header the microprograms read; a lit vertex is four quadwords, and a skinned part's
    // blocks are aligned to four vertices.
    ReserveVifUnpack(&packets[STRIP_PACKET_POSITIONS], VIF_UNPACK_V4_16, 3, VERTEX_PACKET_HEADER_ADDR, NULL, &strip->unpack);
    s32 offset = VERTEX_PACKET_ARRAYS_ADDR;
    FillMemory(strip->unpack, 0, sizeof(StripUnpackHeader));
    strip->unpack->arrayStride = VERTEX_PACKET_LIT_STRIDE;
    strip->unpack->litScale = strip->litScale * 0x7FA6 / 0xFF;
    strip->unpack->arrayOffset = offset;
    offset += vertexCount * VERTEX_PACKET_LIT_STRIDE;
    strip->unpack->arraysEnd = offset;
    if (strip->boneCount != 0 || self->morphWeightCount != 0) {
        part->skinned = 1;
    }
    if (part->skinned) {
        offset += (((vertexCount + 3) & ~3) - vertexCount) * VERTEX_PACKET_LIT_STRIDE;
    }
    strip->unpack->vertexScratch = offset;
    offset += vertexCount;
    // The first packet: the positions with the fog term in w, then the bone weights and the morph targets'
    // position deltas.
    WriteVifStcycl(&packets[STRIP_PACKET_POSITIONS], 1, VERTEX_PACKET_LIT_STRIDE);
    f32* outPositions;
    ReserveVifUnpack(&packets[STRIP_PACKET_POSITIONS], VIF_UNPACK_V4_32, vertexCount, strip->unpack->arrayOffset + 3, NULL,
                     &outPositions);
    WriteVifStcycl(&packets[STRIP_PACKET_POSITIONS], 1, 1);
    if (outputs->count) {
        *outputs->count = vertexCount;
    }
    if (outputs->points) {
        *outputs->points = (StripPoint*)outPositions;
    }
    if (part->oscillated) {
        StripOscillation* oscillation = (StripOscillation*)AllocateZeroedFrontMemory(sizeof(StripOscillation));
        strip->oscillation = oscillation;
        oscillation->positions = (Vec4*)outPositions;
    }
    s32 i;
    VertexRefs* ref;
    for (i = 0; i < vertexCount; i++) {
        ref = &refs[i];
        *(Vec3*)outPositions = positions[ref->pos];
        if (ref->flags >> VERTEX_REF_STRIP_START_SHIFT) {
            outPositions[3] = part->fogTerms[0] + VERTEX_W_NOT_DRAWN;
        } else {
            outPositions[3] = part->fogTerms[0] + VERTEX_W_DRAWN;
        }
        outPositions += 4;
    }
    WriteStripPrologueMscal(batchIndex, &packets[STRIP_PACKET_POSITIONS]);
    if (strip->boneCount > 0) {
        strip->unpack->boneMatrices = offset;
        offset += strip->boneCount * BONE_MATRIX_QWORDS;
        strip->unpack->weights = offset;
        offset += vertexCount;
        WriteZeroStrow(&packets[STRIP_PACKET_POSITIONS]);
        WriteVifStmask(&packets[STRIP_PACKET_POSITIONS], g_litStripWeightStmasks[strip->boneCount]);
        f32* outWeights;
        ReserveVifUnpack(&packets[STRIP_PACKET_POSITIONS], g_litStripWeightFormats[strip->boneCount], vertexCount,
                         strip->unpack->weights, NULL, &outWeights);
        WriteVifStmask(&packets[STRIP_PACKET_POSITIONS], 0);
        for (i = 0; i < vertexCount; i++) {
            ref = &refs[i];
            for (s32 j = 0; j < strip->boneCount; j++) {
                *outWeights++ = weights[ref->pos * strip->boneCount + j];
            }
        }
        WriteVifMscal(&packets[STRIP_PACKET_POSITIONS], g_skinWeightProgram);
    }
    if (self->morphWeightCount != 0) {
        strip->unpack->weights = offset;
        offset += self->morphWeightCount;
        for (s32 k = 0; k < self->morphWeightCount; k++) {
            WriteVifUnpack(&packets[STRIP_PACKET_POSITIONS], VIF_UNPACK_S_32, 1, &k, VERTEX_PACKET_PASS_PARAMS_ADDR);
            Vec3* deltas;
            ReserveVifUnpack(&packets[STRIP_PACKET_POSITIONS], VIF_UNPACK_V3_32, vertexCount, strip->unpack->vertexScratch,
                             NULL, &deltas);
            u16* targetIndices = morphTargets[k].pos;
            for (i = 0; i < vertexCount; i++) {
                ref = &refs[i];
                Vec3* target = &morphPositions[targetIndices[i]];
                deltas[i].x = target->x - positions[ref->pos].x;
                deltas[i].y = target->y - positions[ref->pos].y;
                deltas[i].z = target->z - positions[ref->pos].z;
            }
            WriteVifMscal(&packets[STRIP_PACKET_POSITIONS], g_positionMorphProgram);
            WriteVifFlushE(&packets[STRIP_PACKET_POSITIONS]);
        }
    }
    // The second packet: the normals (in groups of four vertices, one coordinate to a quadword, when skinned
    // without bones or morphs) and the colors, with the morph targets' normal deltas.
    WriteVifStcycl(&packets[STRIP_PACKET_NORMALS], 1, VERTEX_PACKET_LIT_STRIDE);
    NormalGroup* quads;
    f32* outNormals;
    if (part->skinned && strip->boneCount == 0 && self->morphWeightCount == 0) {
        ReserveVifUnpack(&packets[STRIP_PACKET_NORMALS], VIF_UNPACK_V4_32, (vertexCount + 3) & ~3, strip->unpack->arrayOffset,
                         NULL, &quads);
        outNormals = NULL;
    } else {
        ReserveVifUnpack(&packets[STRIP_PACKET_NORMALS], VIF_UNPACK_V4_32, vertexCount, strip->unpack->arrayOffset, NULL,
                         &outNormals);
        quads = NULL;
    }
    u8* outColors;
    ReserveVifUnpack(&packets[STRIP_PACKET_NORMALS], VIF_UNPACK_V4_8, vertexCount, strip->unpack->arrayOffset + 1, NULL,
                     &outColors);
    WriteVifStcycl(&packets[STRIP_PACKET_NORMALS], 1, 1);
    if (strip->boneCount > 0) {
        WriteVifMscal(&packets[STRIP_PACKET_NORMALS], g_litSkinWeightProgram);
    }
    if (self->morphWeightCount > 0) {
        for (s32 m = 0; m < self->morphWeightCount; m++) {
            if (m > 0) {
                WriteVifFlushE(&packets[STRIP_PACKET_NORMALS]);
            }
            Vec3* normalDeltas;
            ReserveVifUnpack(&packets[STRIP_PACKET_NORMALS], VIF_UNPACK_V3_32, vertexCount, strip->unpack->vertexScratch, NULL,
                             &normalDeltas);
            u16* targetIndices = morphTargets[m].nrm;
            for (i = 0; i < vertexCount; i++) {
                ref = &refs[i];
                Vec3* target = &morphNormals[targetIndices[i]];
                normalDeltas[i].x = target->x - normals[ref->nrm].x;
                normalDeltas[i].y = target->y - normals[ref->nrm].y;
                normalDeltas[i].z = target->z - normals[ref->nrm].z;
            }
            WriteVifMscal(&packets[STRIP_PACKET_NORMALS], g_normalMorphProgram);
        }
        WriteVifMscal(&packets[STRIP_PACKET_NORMALS], g_normalizeNormalsProgram);
    }
    WriteVifMscal(&packets[STRIP_PACKET_NORMALS], g_startLightingProgram);
    // The colors as in an unlit strip; each normal carries the color's brightness in w.
    for (i = 0; i < vertexCount; i++) {
        ref = &refs[i];
        s32 j;
        if ((ref->flags & VERTEX_REF_TINT_MASK) == VERTEX_REF_NO_TINT) {
            for (j = 0; j < 4; j++) {
                outColors[j] = (material->color[j] + 1) >> 1;
            }
        } else {
            for (j = 0; j < 4; j++) {
                outColors[j] = TintHalved(material->color[j], tints[ref->flags & VERTEX_REF_TINT_MASK][j]);
            }
        }
        if (outNormals) {
            if (ref->nrm == VERTEX_REF_NONE) {
                outNormals[0] = outNormals[1] = outNormals[2] = 0.0f;
            } else {
                *(Vec3*)outNormals = normals[ref->nrm];
            }
            outNormals[3] = (outColors[0] + outColors[1] + outColors[2]) * 0.33333334f;
            outNormals += 4;
        }
        outColors += 4;
    }
    if (quads) {
        for (i = 0; i < vertexCount; i += 4) {
            for (s32 j = 0; j < 4; j++) {
                if (i + j < vertexCount) {
                    quads->x[j] = normals[refs[i + j].nrm].x;
                    quads->y[j] = normals[refs[i + j].nrm].y;
                    quads->z[j] = normals[refs[i + j].nrm].z;
                } else {
                    quads->x[j] = quads->y[j] = quads->z[j] = 0.0f;
                }
            }
            FillMemory(quads->w, 0, sizeof(quads->w));
            quads++;
        }
    }
    // The third packet: the UVs, the cursor's texture coordinate offsets, the oscillator's frames and the GS
    // packets of the material's passes.
    WriteVifStcycl(&packets[STRIP_PACKET_TEXTURES], 1, VERTEX_PACKET_LIT_STRIDE);
    f32* outTexCoords;
    ReserveVifUnpack(&packets[STRIP_PACKET_TEXTURES], VIF_UNPACK_V3_32, vertexCount, strip->unpack->arrayOffset, NULL,
                     &outTexCoords);
    WriteVifStcycl(&packets[STRIP_PACKET_TEXTURES], 1, 1);
    if (outputs->coords) {
        *outputs->coords = (StripCoord*)outTexCoords;
    }
    for (i = 0; i < vertexCount; i++) {
        ref = &refs[i];
        if (ref->uv == VERTEX_REF_NONE) {
            outTexCoords[0] = outTexCoords[1] = 0.0f;
        } else {
            outTexCoords[0] = uvs[ref->uv].u;
            outTexCoords[1] = uvs[ref->uv].v;
        }
        outTexCoords[2] = 1.0f;
        outTexCoords += 3;
    }
    MaterialCursor* cursor = NULL;
    if (part->animator) {
        cursor = part->animator->methods->findCursor(part->animator, material);
    }
    if (!cursor && material->animator) {
        cursor = material->animator->methods->findCursor(material->animator, material);
    }
    if (cursor && (cursor->flags & MATERIAL_CURSOR_COORDS)) {
        s32 coordsSize;
        u8* coords;
        ReserveVifUnpack(&packets[STRIP_PACKET_TEXTURES], VIF_UNPACK_V2_32, 1, VERTEX_PACKET_PASS_PARAMS_ADDR, &coordsSize,
                         &coords);
        AddTexCoordOffsetCopy(coords, coordsSize, cursor);
        WriteVifMscal(&packets[STRIP_PACKET_TEXTURES], g_texCoordOffsetProgram);
    }
    if (strip->oscillation) {
        StripOscillation* oscillation = strip->oscillation;
        for (s32 frame = 0; frame < part->oscillated->frameCount; frame++) {
            ReserveVifUnpack(&packets[STRIP_PACKET_TEXTURES], VIF_UNPACK_V4_32, vertexCount, offset, NULL,
                             &oscillation->vertexTerms[frame]);
            if (part->oscillated->movesTexCoords) {
                WriteVifUnpackRef(&packets[STRIP_PACKET_TEXTURES], VIF_UNPACK_V4_32, 4, NULL, VERTEX_PACKET_PASS_PARAMS_ADDR,
                                  &oscillation->texCoordFrameTags[frame]);
                WriteVifMscal(&packets[STRIP_PACKET_TEXTURES], g_texCoordOscillationProgram);
                WriteVifFlushE(&packets[STRIP_PACKET_TEXTURES]);
            }
            if (part->oscillated->movesPositions) {
                WriteVifUnpackRef(&packets[STRIP_PACKET_TEXTURES], VIF_UNPACK_V4_32, 4, NULL, VERTEX_PACKET_PASS_PARAMS_ADDR,
                                  &oscillation->positionFrameTags[frame]);
                WriteVifMscal(&packets[STRIP_PACKET_TEXTURES], g_litPositionOscillationProgram);
                WriteVifFlushE(&packets[STRIP_PACKET_TEXTURES]);
            }
        }
        strip->unpack->weights = offset;
        offset += vertexCount;
    }
    WriteVifMscal(&packets[STRIP_PACKET_TEXTURES], g_litBatchProjectProgram);
    s32 slot = 0;
    for (s32 pass = 0; pass < material->passCount; pass++) {
        MaterialPass* source = &material->passes[pass];
        s32 frameSize;
        u8* frameData;
        ReserveVifUnpack(&packets[STRIP_PACKET_TEXTURES], VIF_UNPACK_V4_32, source->frameQuadwords, offset, &frameSize,
                         &frameData);
        AddMaterialPassCopy(material, source, frameData, frameSize, vertexCount, cursor);
        strip->unpack->frameOffsets[slot++] = offset;
        offset += source->frameQuadwords;
    }
    if (part->oscillated) {
        CloseDmaTag(&packets[STRIP_PACKET_TEXTURES]);
        AddDmaReturnTag(&packets[STRIP_PACKET_TEXTURES]);
    }
}

// The unpack codes the part drawer writes (into the current VU1 buffer) and where its packets go
// in VU1 memory.
#define VIF_UNPACK_V4_TO_BUFFER \
    (VIF_CODE_UNPACK | VIF_UNPACK_V4_32 << VIF_UNPACK_FORMAT_SHIFT | VIF_UNPACK_TO_BUFFER | VIF_UNPACK_UNSIGNED)
#define VIF_UNPACK_V1_TO_BUFFER \
    (VIF_CODE_UNPACK | VIF_UNPACK_S_32 << VIF_UNPACK_FORMAT_SHIFT | VIF_UNPACK_TO_BUFFER | VIF_UNPACK_UNSIGNED)
// Where the outline color goes in a buffer: in the outline's GS state.
#define PART_OUTLINE_COLOR_ADDRESS 0x1A

// Builds the two packets that give a lit strip of a part that is not skinned the lighting kept in its
// cache (CaptureStaticLighting fills in the colors): the base colors, and the lights' layers.
void BuildStripLightingPackets(ModelPart* part, ModelStrip* strip, StripDrawCache* packets)
{
    if (strip->material->kind != MATERIAL_KIND_LIT || part->skinned) {
        return;
    }
    VifWriter writer;
    s32 vertexCount = (strip->unpack->arraysEnd - strip->unpack->arrayOffset) / VERTEX_PACKET_LIT_STRIDE;
    AllocateFrontPacketBuffer(&writer, (vertexCount + 7) / 4, PACKET_MEMORY_LIGHT_CACHE);
    WriteVifStcycl(&writer, 1, VERTEX_PACKET_LIT_STRIDE);
    ReserveVifUnpack(&writer, VIF_UNPACK_V4_8, vertexCount, strip->unpack->arrayOffset + 1, NULL, &packets->baseColors);
    WriteVifStcycl(&writer, 1, 1);
    WriteVifMscal(&writer, g_litBatchFinishProgram);
    DetachPacketBuffer(&writer, &packets->baseColorQwc, &packets->baseColorPacket);
    AllocateFrontPacketBuffer(&writer, (vertexCount + 4) / 2, PACKET_MEMORY_LIGHT_CACHE);
    WriteVifStcycl(&writer, 1, VERTEX_PACKET_LIT_STRIDE);
    ReserveVifUnpack(&writer, VIF_UNPACK_V4_8, vertexCount, strip->unpack->arrayOffset + 2, NULL, &packets->lightColors);
    WriteVifStcycl(&writer, 1, 1);
    ReserveVifUnpack(&writer, VIF_UNPACK_V4_8, vertexCount, strip->unpack->arraysEnd, NULL, NULL);
    WriteVifMscal(&writer, g_litBatchLightLayersProgram);
    DetachPacketBuffer(&writer, &packets->lightColorQwc, &packets->lightColorPacket);
}

// Starts the model when its object starts: binds the animators, builds the prebuilt chains and puts the
// oscillated parts on their oscillators.
void StartPlacedObjectModel(PlacedObjectModel* self, PlacedObject* object)
{
    for (s32 i = 0; i < self->partCount; i++) {
        ModelPart* part = &self->parts[i];
        MaterialAnimator* animator = part->animator;
        if (animator) {
            animator->methods->bind(animator);
        }
        BuildModelPartDmaChains(self, part, &self->partStates[i], object);
    }
    for (OscillatedPart* oscillated = self->oscillatedParts; oscillated; oscillated = oscillated->next) {
        Oscillator* oscillator =
            (Oscillator*)FindFirstObjectById(object->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST,
                                             oscillated->oscillatorId, object);
        if (oscillator) {
            AttachPartToOscillator(oscillator, object, oscillated->part);
        }
    }
}

// Finds the object of each bone, near the model's own, and keeps where the model's object is in its
// space.
void BindModelBones(PlacedObjectModel* self, PlacedObject* object)
{
    for (s32 i = 0; i < self->boneCount; i++) {
        ModelBone* bone = &self->bones[i];
        bone->object = (PlacedObject*)FindNearestObjectById(object->world, self->boneIds[i], object);
        if (bone->object) {
            Mat4A ownerFrame;
            BuildMatrixFromRotationAndTranslation(&object->worldPos, &object->worldRot, &ownerFrame);
            Mat4A targetInverse;
            InvertRigidTransform(&bone->object->worldPos, &bone->object->worldRot, &targetInverse);
            bone->bindMatrix = MultiplyMatrices(targetInverse, ownerFrame);
        }
    }
}

// Copies a model for a copy of its object. What changes with the object is the copy's own; the parts
// stay shared unless one has an animator that changes its packets or is oscillated.
void CopyPlacedObjectModel(PlacedObjectModel* self, PlacedObject* owner, PlacedObjectModel* src)
{
    s32 i;
    CopyMemory(self, src, sizeof(PlacedObjectModel));
    self->animatorCount = 0;
    self->bones = (ModelBone*)AllocateZeroedFrontMemory(self->boneCount * sizeof(ModelBone));
    self->morphWeights = (f32*)CopyToFrontMemory(self->morphWeightCount * sizeof(f32), self->morphWeights);
    self->partStates = (ModelPartState*)CopyToFrontMemory(self->partCount * sizeof(ModelPartState), self->partStates);
    ModelPart* oldParts = self->parts;
    for (i = 0; i < self->partCount; i++) {
        ModelPart* part = &self->parts[i];
        if ((part->animator && (part->animator->cursor.flags & MATERIAL_CURSOR_PER_INSTANCE)) || part->oscillated) {
            self->parts = (ModelPart*)CopyToFrontMemory(self->partCount * sizeof(ModelPart), self->parts);
            break;
        }
    }
    OscillatedPart** tail = &self->oscillatedParts;
    OscillatedPart* source = self->oscillatedParts;
    while (source) {
        OscillatedPart* copy = (OscillatedPart*)CopyToFrontMemory(sizeof(OscillatedPart), source);
        copy->object = owner;
        FixMovedPointer(&copy->part, self->partCount * sizeof(ModelPart), (u8*)oldParts, (u8*)self->parts);
        copy->part->oscillated = copy;
        *tail = copy;
        tail = &copy->next;
        source = copy->next;
    }
    *tail = NULL;
    for (i = 0; i < self->partCount; i++) {
        CopyModelPart(self, &self->parts[i], &self->partStates[i]);
    }
    CollectModelAnimators(self);
}

// Gives a copied part its own cache and, when its packets change (it is animated or oscillated), its own
// strips, animator and packets.
void CopyModelPart(PlacedObjectModel* owner, void* partArg, void* stateArg)
{
    ModelPart* part = (ModelPart*)partArg;
    ModelPartState* state = (ModelPartState*)stateArg;
    state->strips = (StripDrawCache*)CopyToFrontMemory(part->stripCount * sizeof(StripDrawCache), state->strips);
    if (part->animator) {
        owner->animatorCount++;
    }
    s32 animated = part->animator && (part->animator->cursor.flags & MATERIAL_CURSOR_PER_INSTANCE);
    s32 oscillated = part->oscillated != NULL;
    s32 copiesBefore;
    if (animated || oscillated) {
        copiesBefore = g_packetCopyCount;
        part->strips = (ModelStrip*)CopyToFrontMemory(part->stripCount * sizeof(ModelStrip), part->strips);
        if (part->animator) {
            part->animator = (MaterialAnimator*)CopyToFrontMemory(GetAnimatorSize(part->animator->type), part->animator);
            MaterialCursor* cursor = &part->animator->cursor;
            CursorLink* links = cursor->links;
            cursor->links = NULL;
            for (CursorLink* link = links; link; link = link->next) {
                PacketCopy* target = link->copy;
                if (link->pass) {
                    AddMaterialPassCopy(cursor->material, link->pass, target->dstAddr, target->size, target->vertexCount, cursor);
                } else {
                    AddTexCoordOffsetCopy(target->dstAddr, target->size, cursor);
                }
            }
        }
    }
    for (s32 i = 0; i < part->stripCount; i++) {
        ModelStrip* strip = &part->strips[i];
        StripDrawCache* stripCache = &state->strips[i];
        // Copy the strip's packets. The packet copies in the old ones are added again, once, in the new.
        if (animated || oscillated) {
            for (s32 j = 0; j < STRIP_PACKET_COUNT; j++) {
                u8* old = strip->packets[j];
                if (old) {
                    s32 size = strip->qwc[j] * 16;
                    u8* end = old + size;
                    strip->packets[j] = (u8*)CopyToFrontMemory(size, old);
                    for (s32 k = 0; k < copiesBefore; k++) {
                        PacketCopy* oldCopy = &g_packetCopies[k];
                        if (oldCopy->dstAddr >= old && oldCopy->dstAddr < end) {
                            s32 alreadyCopied = 0;
                            for (s32 m = copiesBefore; m < g_packetCopyCount; m++) {
                                PacketCopy* added = &g_packetCopies[m];
                                if (added->dstAddr == oldCopy->dstAddr) {
                                    alreadyCopied = 1;
                                    break;
                                }
                            }
                            if (!alreadyCopied) {
                                MaterialPass* pass = NULL;
                                for (s32 n = 0; n < strip->material->passCount; n++) {
                                    MaterialPass* candidate = &strip->material->passes[n];
                                    u8* begin = (u8*)candidate->frames;
                                    u8* limit = begin + strip->material->frameCount * candidate->frameQuadwords * 16;
                                    if (oldCopy->source >= begin && oldCopy->source < limit) {
                                        pass = candidate;
                                        break;
                                    }
                                }
                                AddMaterialPassCopy(strip->material, pass, oldCopy->dstAddr, oldCopy->size,
                                                    oldCopy->vertexCount, NULL);
                            }
                        }
                    }
                    RebasePacketCopies(copiesBefore, size, old, strip->packets[j]);
                    if (oscillated) {
                        strip->oscillation = (StripOscillation*)CopyToFrontMemory(sizeof(StripOscillation), strip->oscillation);
                        FixMovedPointer(&strip->oscillation->positions, strip->qwc[j] * 16, old, strip->packets[j]);
                        for (s32 k = 0; k < STRIP_OSCILLATION_FRAME_CAPACITY; k++) {
                            FixMovedPointer(&strip->oscillation->positionFrameTags[k], strip->qwc[j] * 16, old,
                                            strip->packets[j]);
                            FixMovedPointer(&strip->oscillation->texCoordFrameTags[k], strip->qwc[j] * 16, old,
                                            strip->packets[j]);
                            FixMovedPointer(&strip->oscillation->vertexTerms[k], strip->qwc[j] * 16, old, strip->packets[j]);
                        }
                    }
                }
            }
        }
        BuildStripLightingPackets(part, strip, stripCache);
    }
}

// Steps the animators of a model and its oscillators, each once a frame however many models share it.
void UpdateModelAnimators(PlacedObjectModel* self, PlacedObject* object, f32 dt)
{
    for (s32 i = 0; i < object->model.animatorCount; i++) {
        MaterialAnimator* animator = object->model.animators[i];
        if (ClaimAnimatorStep(animator) && animator->methods->step) {
            animator->methods->step(animator, dt);
        }
    }
    for (OscillatedPart* link = self->oscillatedParts; link; link = link->next) {
        EvaluateOscillator(link->oscillator);
    }
}

// The updateLinkConstraint method: bends the two-bone chain of an object whose link has one.
void UpdateLinkConstraint(PlacedObject* self)
{
    LinkRecord* link = self->linkRecord;
    if (link && (link->flags & LINK_CHAIN_SEGMENT) && link->chainDirty) {
        SolveTwoBoneChain(link->chainOwner);
    }
}

// The updateBoneMatrices method: works out each bone's matrix from the pose the model was bound in to
// where its object is now, in the frame the model is drawn in (transform, or null for the object's own).
void UpdateModelBoneMatrices(PlacedObject* self, FadedTransform* transform)
{
    Mat4A toObject;
    Mat4A toDrawn;
    PlacedObjectModel* model = &self->model;

    if (model->boneCount > 0) {
        InvertRigidTransform(&self->worldPos, &self->worldRot, &toObject);
        if (transform) {
            InvertRigidTransform((const Vec4*)transform->matrix.m[3], (const Mat3*)&transform->matrix, &toDrawn);
        } else {
            toDrawn = toObject;
        }
        for (s32 i = 0; i < model->boneCount; i++) {
            ModelBone* bone = &model->bones[i];
            if (bone->object) {
                bone->object->descriptor()->updateLinkConstraint(bone->object);
                LinkRecord* link = bone->object->linkRecord;
                Mat4A boneFrame;
                Mat4A inObjectSpace;
                if (link && (link->flags & LINK_OWN_DRAW_MATRIX) && link->hasDrawMatrix) {
                    boneFrame = link->drawMatrix;
                    inObjectSpace = MultiplyMatrices(toDrawn, boneFrame);
                } else {
                    BuildMatrixFromRotationAndTranslation(&bone->object->worldPos, &bone->object->worldRot, &boneFrame);
                    inObjectSpace = MultiplyMatrices(toObject, boneFrame);
                }
                bone->skinMatrix = MultiplyMatrices(inObjectSpace, bone->bindMatrix);
            }
        }
    }
}

// A write to a GS register in a GIF packet.
struct GifAdWrite {
    u64 data;
    u64 address;
};

// Builds the chains that draw a whole part unlit or with cached lighting, for a part without bones or
// morph weights: one for each VU1 buffer its first batch may go in.
void BuildModelPartDmaChains(PlacedObjectModel* model, ModelPart* part, ModelPartState* state, PlacedObject*)
{
    VifWriter writer;
    s32 i;
    s32 k;

    if (part->skinned || !state || model->morphWeightCount) {
        return;
    }
    for (i = 0; i < part->stripCount; i++) {
        if (part->strips[i].boneCount) {
            return;
        }
    }
    for (k = 0; k < part->outlineCount; k++) {
        if (part->outlines[k].boneCount) {
            return;
        }
    }
    for (s32 chainIndex = 0; chainIndex < MODEL_PART_CHAIN_COUNT; chainIndex++) {
        PushBackMemoryMark();
        AllocateBackPacketBuffer(&writer, 0x1000);
        s32 batchCount = 0;
        s32 bufferBase = chainIndex == 0 ? VU1_BUFFER_FIRST_BASE : VU1_BUFFER_BASE_SUM - VU1_BUFFER_FIRST_BASE;
        for (i = 0; i < part->stripCount; i++) {
            ModelStrip* strip = &part->strips[i];
            StripDrawCache* stripCache = &state->strips[i];
            bufferBase = VU1_BUFFER_BASE_SUM - bufferBase;
            if (batchCount++ > 0) {
                BeginDmaTag(&writer);
                WriteVifBaseOffset(&writer, bufferBase, 0);
                CloseDmaTag(&writer);
            }
            switch (strip->material->kind) {
            case MATERIAL_KIND_LIT:
                AddDmaRefTag(&writer, strip->qwc[STRIP_PACKET_POSITIONS], strip->packets[STRIP_PACKET_POSITIONS]);
                if (part->oscillated) {
                    AddDmaCallTag(&writer, strip->packets[STRIP_PACKET_TEXTURES]);
                } else {
                    AddDmaRefTag(&writer, strip->qwc[STRIP_PACKET_TEXTURES], strip->packets[STRIP_PACKET_TEXTURES]);
                }
                AddDmaRefTag(&writer, stripCache->baseColorQwc, stripCache->baseColorPacket);
                AddDmaRefTag(&writer, stripCache->lightColorQwc, stripCache->lightColorPacket);
                break;
            case MATERIAL_KIND_UNLIT:
            case MATERIAL_KIND_VOLUME:
            case MATERIAL_KIND_RENDER_TO_TEXTURE:
            case MATERIAL_KIND_SKY:
            case MATERIAL_KIND_OVERLAY:
            case MATERIAL_KIND_WARP_PAGE:
            case MATERIAL_KIND_DEST_ALPHA_MASK:
            case MATERIAL_KIND_DEST_ALPHA_BLEND:
                if (part->oscillated) {
                    AddDmaCallTag(&writer, strip->packets[STRIP_PACKET_POSITIONS]);
                } else {
                    AddDmaRefTag(&writer, strip->qwc[STRIP_PACKET_POSITIONS], strip->packets[STRIP_PACKET_POSITIONS]);
                }
                break;
            }
        }
        for (k = 0; k < part->outlineCount; k++) {
            ModelOutline* outline = &part->outlines[k];
            bufferBase = VU1_BUFFER_BASE_SUM - bufferBase;
            BeginDmaTag(&writer);
            if (batchCount++ > 0) {
                WriteVifBaseOffset(&writer, bufferBase, 0);
            }
            GifAdWrite colorWrite;
            colorWrite.address = GS_RGBAQ;
            colorWrite.data = PackRgbaq(g_defaultOutlineColor.a, g_defaultOutlineColor.r, g_defaultOutlineColor.g,
                                        g_defaultOutlineColor.b);
            WriteVifUnpack(&writer, VIF_UNPACK_V4_32, 1, &colorWrite, PART_OUTLINE_COLOR_ADDRESS);
            CloseDmaTag(&writer);
            AddDmaRefTag(&writer, outline->qwc, outline->packet);
        }
        AddDmaReturnTag(&writer);
        DetachPacketBufferCopy(&writer, &state->chainQwc[chainIndex], NULL, &state->chain[chainIndex], PACKET_MEMORY_PART_CHAIN);
        PopBackMemoryMark();
        if (batchCount < 2) {
            state->chainQwc[1] = state->chainQwc[0];
            state->chain[1] = state->chain[0];
            return;
        }
    }
}

// Goes on to the other VU1 buffer for the next batch.
void SwitchVu1Buffer(void)
{
    g_vu1BufferBase = VU1_BUFFER_BASE_SUM - g_vu1BufferBase;
    WriteVifBaseOffset(&g_vifPacketWriter, g_vu1BufferBase, 0);
}

// What a part's first batch starts with, the same block for every microprogram as a VertexBatch's (vertex_batch.h).
struct PartBatchHeader {
    Mat4A transform;
    Mat4A rigidInverse;     // of the transform
    Vec4U fog;
    f32 alphaScale;         // multiplies each vertex's alpha
    s32 lightingMode;       // LightingMode
    s32 cullBackfaces;      // 1 drops the triangles facing away
    s32 brightestTone;      // the brightest LightTone among the part's lights
    Vec4 center;            // the part's center in the world; w: World::brightness, or 1.0 with MODEL_PART_FULL_BRIGHT
};
#define PART_HEADER_QWORDS 11

namespace VifPacketWriter {
    // Opens a CNT tag whose count Close fills in.
    static inline u32* Open(VifWriter* w)
    {
        u32* tag = (u32*)w->cur;
        *(u64*)w->cur = DMA_TAG_CNT;
        w->cur += 16;
        return tag;
    }
    // A CNT tag of one quadword (its four VIF codes follow).
    static inline void OneQuadwordCnt(VifWriter* w)
    {
        *(u64*)w->cur = DMA_TAG_CNT | 1;
        w->cur += 16;
    }
    static inline void Word(VifWriter* w, u32 v)
    {
        *(u32*)w->cur = v;
        w->cur += 4;
    }
    static inline void Copy(VifWriter* w, void* src, s32 size)
    {
        CopyWords(w->cur, src, size >> 2);
        w->cur += size;
    }
    // Pads the packet with NOPs to a quadword.
    static inline void Pad(VifWriter* w)
    {
        while ((uptr)w->cur & 0xF) {
            *(u32*)w->cur = 0;
            w->cur += 4;
        }
    }
    static inline void Close(VifWriter* w, u32* tag)
    {
        *tag |= ((w->cur - (u8*)tag) >> 4) - 1;
    }
    static inline void Refs(VifWriter* w, s32 qwc, void* addr)
    {
        *(u64*)w->cur = (s64)(qwc | DMA_TAG_REFS) | ((s64)addr << 32);
        w->cur += 16;
    }
    static inline void Call(VifWriter* w, void* addr)
    {
        *(u64*)w->cur = ((s64)addr << 32) | DMA_TAG_CALL;
        w->cur += 16;
    }
    // A quadword of its own that starts a microprogram (mscal is VIF_CODE_MSCAL or _MSCALF),
    // followed by the code `then` and two NOPs.
    static inline void StartMicroprogram(VifWriter* w, u32 mscal, u8* program, u32 then)
    {
        OneQuadwordCnt(w);
        Word(w, ((u32)program >> 3) | mscal);
        Word(w, then);
        Word(w, 0);
        Word(w, 0);
    }
    // An unpack of num quadwords to addr.
    static inline void UnpackV4(VifWriter* w, void* src, s32 num, u32 addr)
    {
        *(u32*)w->cur = (num << 16) | addr | VIF_UNPACK_V4_TO_BUFFER;
        w->cur += 4;
        Copy(w, src, num << 4);
    }
    // An unpack of size bytes with its command word and address.
    static inline void UnpackAt(VifWriter* w, void* src, s32 size, u32 cmd, u32 addr)
    {
        Word(w, cmd | addr);
        Copy(w, src, size);
    }
}

// The alpha a model's outline is drawn with: at most half, but for full.
static inline u8 LimitOutlineAlpha(u8 a)
{
    if (a <= MODEL_ALPHA_HALF) {
        return a;
    }
    if (a < GS_ALPHA_ONE) {
        return MODEL_ALPHA_HALF;
    }
    return GS_ALPHA_ONE;
}

// Goes on to the other VU1 buffer and opens a batch's packet; the part's header leads the first one.
static inline u32* OpenPartBatch(s32 batchCount, PartBatchHeader* header)
{
    g_vu1BufferBase = VU1_BUFFER_BASE_SUM - g_vu1BufferBase;
    u32* tag = VifPacketWriter::Open(&g_vifPacketWriter);
    VifPacketWriter::Word(&g_vifPacketWriter, g_vu1BufferBase | VIF_CODE_BASE);
    VifPacketWriter::Word(&g_vifPacketWriter, VIF_CODE_OFFSET);
    if (batchCount == 1) {
        VifPacketWriter::UnpackV4(&g_vifPacketWriter, header, PART_HEADER_QWORDS, 0);
    }
    return tag;
}

// Sends one of a strip's packets. That of an oscillated part is a chain.
static inline void SendStripPacket(ModelPart* part, ModelStrip* strip, s32 index)
{
    if (part->oscillated) {
        VifPacketWriter::Call(&g_vifPacketWriter, strip->packets[index]);
    } else {
        VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[index], strip->packets[index]);
    }
}

// The deferred draw of a model part: its header, then its strips, each with its bones, weights and
// lights and followed by the projectors that reach it, then its outlines.
void DrawModelPart(ModelPartRequest* self)
{
    PartBatchHeader header;
    Light* lights[128];
    TextureProjector* projectors[16];
    ModelPart* part = self->part;
    PlacedObject* owner = self->obj;
    ModelPartState* state = self->state;
    PlacedObjectModel* model = self->model;
    s32 i;

    header.transform = self->transform.matrix;
    InvertRigidTransform((const Vec4*)self->transform.matrix.m[3], (const Mat3*)&self->transform.matrix, &header.rigidInverse);
    header.fog = part->fog;
    s32 staticLightCount = 0;
    s32 lightCount = 0;
    if (part->lit) {
        if (part->portraitWindow) {
            lightCount = 1;
            staticLightCount = 1;
            lights[0] = part->portraitWindow->light;
            header.center = self->pos;
            header.lightingMode = LIGHTING_MODE_GROUPED;
            header.brightestTone = LIGHT_TONE_BRIGHT;
        } else if (part->skinned) {
            header.brightestTone = CollectLightsForSphere(g_currentWorld, &self->pos, part->radius, LIGHT_GROUP_STATIC,
                                                          ARRAY_COUNT(lights), &staticLightCount, &lightCount, lights);
            header.center = self->pos;
            header.lightingMode = LIGHTING_MODE_GROUPED;
        } else if (!state) {
            header.brightestTone = CollectLightsForSphere(g_currentWorld, &self->pos, part->radius,
                                                          LIGHT_GROUP_STATIC | LIGHT_GROUP_SKIPS_SKINNED,
                                                          ARRAY_COUNT(lights), &staticLightCount, &lightCount, lights);
            header.lightingMode = LIGHTING_MODE_COLLECTED;
        } else if (state->lightFrame >= g_lightingChangeFrame) {
            if (g_hasDynamicLights) {
                header.brightestTone = CollectLightsForSphere(g_currentWorld, &self->pos, part->radius, LIGHT_GROUP_SKIPS_SKINNED,
                                                              ARRAY_COUNT(lights), NULL, &lightCount, lights);
            }
            if (lightCount != 0) {
                header.lightingMode = LIGHTING_MODE_CACHED_AND_DYNAMIC;
                if (header.brightestTone < state->brightestTone) {
                    header.brightestTone = state->brightestTone;
                }
            } else {
                header.lightingMode = LIGHTING_MODE_CACHED;
                header.brightestTone = state->brightestTone;
            }
        } else {
            header.brightestTone = CollectLightsForSphere(g_currentWorld, &self->pos, part->radius,
                                                          LIGHT_GROUP_STATIC | LIGHT_GROUP_SKIPS_SKINNED | LIGHT_GROUP_FROZEN,
                                                          ARRAY_COUNT(lights), &staticLightCount, &lightCount, lights);
            if (staticLightCount == 0 && lightCount > 0) {
                header.lightingMode = LIGHTING_MODE_COLLECTED;
            } else {
                header.lightingMode = LIGHTING_MODE_RECOLLECTED;
                state->lightFrame = g_frameCount;
            }
            state->brightestTone = header.brightestTone;
        }
    } else {
        header.lightingMode = LIGHTING_MODE_UNLIT;
        header.brightestTone = LIGHT_TONE_BRIGHT;
    }

    s32 useCachedProjectors = state && (owner->desc->flags & CLASS_FLAG_COLLIDER) && ((Collider*)owner)->faceStarts;
    s32 projectorCount = 0;
    if (!useCachedProjectors && (part->flags & (MODEL_PART_RECEIVES_SHADOWS | MODEL_PART_RECEIVES_PROJECTED_LIGHT))) {
        CollectTextureProjectorsInReach(g_currentWorld, &self->pos, ARRAY_COUNT(projectors), &projectorCount, projectors,
                                        part->radius);
    }
    header.alphaScale = self->transform.outerFade;
    header.cullBackfaces = 1;
    if (part->flags & MODEL_PART_FULL_BRIGHT) {
        header.center.w = 1.0f;
    } else {
        header.center.w = g_currentWorld->brightness;
    }
    s32 batchCount = 0;

    // The part's prebuilt chain draws it all, unless a projector reached one of its strips this frame.
    if (state && state->chainQwc[0] != 0
        && (header.lightingMode == LIGHTING_MODE_UNLIT || header.lightingMode == LIGHTING_MODE_CACHED)
        && (useCachedProjectors || projectorCount == 0)
        && !(model->outlineFlags & (MODEL_OUTLINE_HIDDEN | MODEL_OUTLINE_OWN_COLOR))) {
        if (useCachedProjectors) {
            for (i = 0; i < part->stripCount; i++) {
                StripDrawCache* earlier = &state->strips[i];
                if (earlier->projectorCount != 0 && earlier->projectorTime == g_gameClock.time) {
                    goto drawStrips;
                }
            }
        }
        s32 inSecondBuffer = g_vu1BufferBase != VU1_BUFFER_FIRST_BASE;
        g_vu1BufferBase = VU1_BUFFER_BASE_SUM - g_vu1BufferBase;
        u32* tag = VifPacketWriter::Open(&g_vifPacketWriter);
        VifPacketWriter::Word(&g_vifPacketWriter, g_vu1BufferBase | VIF_CODE_BASE);
        VifPacketWriter::Word(&g_vifPacketWriter, VIF_CODE_OFFSET);
        VifPacketWriter::UnpackV4(&g_vifPacketWriter, &header, PART_HEADER_QWORDS, 0);
        VifPacketWriter::Pad(&g_vifPacketWriter);
        VifPacketWriter::Close(&g_vifPacketWriter, tag);
        VifPacketWriter::Call(&g_vifPacketWriter, state->chain[inSecondBuffer]);
        // The chain switched buffers with each batch but its first.
        if ((part->stripCount + part->outlineCount) & 1) {
            return;
        }
        g_vu1BufferBase = VU1_BUFFER_BASE_SUM - g_vu1BufferBase;
        return;
    }
drawStrips:
    for (i = 0; i < part->stripCount; i++) {
        ModelStrip* strip = &part->strips[i];
        StripDrawCache* stripCache = state ? &state->strips[i] : NULL;
        u32* tag = OpenPartBatch(++batchCount, &header);
        s32 k;
        if (strip->boneCount > 0) {
            u32 addr = strip->unpack->boneMatrices;
            for (k = 0; k < strip->boneCount; k++) {
                VifPacketWriter::UnpackAt(&g_vifPacketWriter, &model->bones[strip->bones[k]].skinMatrix, sizeof(Mat4),
                                          VIF_UNPACK_V4_TO_BUFFER | (BONE_MATRIX_QWORDS << 16), addr);
                addr += BONE_MATRIX_QWORDS;
            }
        }
        s32 weightCount = model->morphWeightCount;
        if (weightCount > 0) {
            VifPacketWriter::UnpackAt(&g_vifPacketWriter, model->morphWeights, weightCount << 2,
                                      (weightCount << 16) | VIF_UNPACK_V1_TO_BUFFER, strip->unpack->weights);
        }
        VifPacketWriter::Pad(&g_vifPacketWriter);
        VifPacketWriter::Close(&g_vifPacketWriter, tag);

        switch (strip->material->kind) {
        case MATERIAL_KIND_LIT:
            VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[STRIP_PACKET_POSITIONS], strip->packets[STRIP_PACKET_POSITIONS]);
            switch (header.lightingMode) {
            case LIGHTING_MODE_CACHED:
                SendStripPacket(part, strip, STRIP_PACKET_TEXTURES);
                VifPacketWriter::Refs(&g_vifPacketWriter, stripCache->baseColorQwc, stripCache->baseColorPacket);
                VifPacketWriter::Refs(&g_vifPacketWriter, stripCache->lightColorQwc, stripCache->lightColorPacket);
                break;
            case LIGHTING_MODE_CACHED_AND_DYNAMIC:
                VifPacketWriter::Refs(&g_vifPacketWriter, stripCache->lightColorQwc, stripCache->lightColorPacket);
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[STRIP_PACKET_NORMALS], strip->packets[STRIP_PACKET_NORMALS]);
                for (k = 0; k < lightCount; k++) {
                    VifPacketWriter::Refs(&g_vifPacketWriter, lights[k]->packetSize, lights[k]->packet);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_finishLightingProgram, VIF_CODE_FLUSHE);
                SendStripPacket(part, strip, STRIP_PACKET_TEXTURES);
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_litBatchFinishProgram, VIF_CODE_FLUSHE);
                break;
            case LIGHTING_MODE_COLLECTED:
            case LIGHTING_MODE_GROUPED:
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[STRIP_PACKET_NORMALS], strip->packets[STRIP_PACKET_NORMALS]);
                for (k = 0; k < lightCount; k++) {
                    VifPacketWriter::Refs(&g_vifPacketWriter, lights[k]->packetSize, lights[k]->packet);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_finishLightingProgram, VIF_CODE_FLUSHE);
                SendStripPacket(part, strip, STRIP_PACKET_TEXTURES);
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCALF, g_litBatchFinishProgram, 0);
                break;
            // The static lights alone first: once they are done an interrupt has CaptureStaticLighting copy the lit
            // colors from VU1 memory to the strip's cache. Then all the lights, if there are dynamic ones.
            case LIGHTING_MODE_RECOLLECTED: {
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[STRIP_PACKET_NORMALS], strip->packets[STRIP_PACKET_NORMALS]);
                for (k = 0; k < staticLightCount; k++) {
                    VifPacketWriter::Refs(&g_vifPacketWriter, lights[k]->packetSize, lights[k]->packet);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_finishLightingProgram,
                                                   VIF_CODE_FLUSHE | VIF_CODE_INTERRUPT);
                LightCaptureRecord* record = g_buildLightCaptures++;
                record->begin = (Vu1LitVertex*)(((g_vu1BufferBase + strip->unpack->arrayOffset) << 4) + VU1_DATA_MEMORY);
                record->end = (Vu1LitVertex*)(((g_vu1BufferBase + strip->unpack->arraysEnd) << 4) + VU1_DATA_MEMORY);
                record->accumulatedLight = (Vu1Color*)(((g_vu1BufferBase + strip->unpack->vertexScratch) << 4) + VU1_DATA_MEMORY);
                record->cache = stripCache;
                if (k < lightCount) {
                    VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[STRIP_PACKET_NORMALS],
                                          strip->packets[STRIP_PACKET_NORMALS]);
                    for (k = 0; k < lightCount; k++) {
                        Light* light = lights[k];
                        VifPacketWriter::Refs(&g_vifPacketWriter, light->packetSize, light->packet);
                    }
                    VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_finishLightingProgram, 0);
                }
                SendStripPacket(part, strip, STRIP_PACKET_TEXTURES);
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCALF, g_litBatchFinishProgram, 0);
                break;
            }
            }
            break;
        case MATERIAL_KIND_UNLIT:
        case MATERIAL_KIND_SKY:
        case MATERIAL_KIND_OVERLAY:
        case MATERIAL_KIND_WARP_PAGE:
        case MATERIAL_KIND_DEST_ALPHA_MASK:
        case MATERIAL_KIND_DEST_ALPHA_BLEND:
            SendStripPacket(part, strip, STRIP_PACKET_POSITIONS);
            break;
        case MATERIAL_KIND_VOLUME:
            SendStripPacket(part, strip, STRIP_PACKET_POSITIONS);
            continue;
        case MATERIAL_KIND_RENDER_TO_TEXTURE:
            SendStripPacket(part, strip, STRIP_PACKET_POSITIONS);
            continue;
        default:
            continue;
        }

        // The projectors that reach the strip's sphere are queued after it.
        if (useCachedProjectors) {
            if (stripCache->projectorTime == g_gameClock.time) {
                projectorCount = stripCache->projectorCount;
            } else {
                projectorCount = 0;
            }
        }
        Vec4 stripCenter;
        f32 stripRadius;
        if (projectorCount != 0) {
            TransformByMatrixWithW(&header.transform, &strip->pos, 1.0f, &stripCenter);
            stripRadius = strip->radius * part->radiusScale;
        }
        for (s32 j = 0; j < projectorCount; j++) {
            TextureProjector* projector;
            if (useCachedProjectors) {
                projector = stripCache->projectors[j];
            } else {
                projector = projectors[j];
                if (!DoesTextureProjectorAffectPart(projector, part->flags)) {
                    continue;
                }
            }
            if (DoesTextureProjectorReachSphere(projector, &stripCenter, stripRadius)) {
                QueueTextureProjectorPacket(projector);
            }
        }
    }

    if (model && (model->outlineFlags & MODEL_OUTLINE_HIDDEN)) {
        return;
    }
    if (self->transform.innerFade <= 0.0f) {
        return;
    }
    for (s32 outlineIndex = 0; outlineIndex < part->outlineCount; outlineIndex++) {
        ModelOutline* outline = &part->outlines[outlineIndex];
        GifAdWrite color;
        if (model && (model->outlineFlags & MODEL_OUTLINE_OWN_COLOR)) {
            u8 alpha = LimitOutlineAlpha((s32)(model->outlineColor[3] * self->transform.innerFade));
            color.address = GS_RGBAQ;
            color.data = PackRgbaq(alpha, model->outlineColor[0], model->outlineColor[1], model->outlineColor[2]);
        } else {
            u8 alpha = LimitOutlineAlpha((s32)(g_defaultOutlineColor.a * self->transform.innerFade));
            color.address = GS_RGBAQ;
            color.data = PackRgbaq(alpha, g_defaultOutlineColor.r, g_defaultOutlineColor.g, g_defaultOutlineColor.b);
        }
        u32* tag = OpenPartBatch(++batchCount, &header);
        if (outline->boneCount > 0) {
            u32 addr = outline->unpack->boneMatrices;
            for (s32 k = 0; k < outline->boneCount; k++) {
                VifPacketWriter::UnpackAt(&g_vifPacketWriter, &model->bones[outline->bones[k]].skinMatrix, sizeof(Mat4),
                                          VIF_UNPACK_V4_TO_BUFFER | (BONE_MATRIX_QWORDS << 16), addr);
                addr += BONE_MATRIX_QWORDS;
            }
        }
        s32 weightCount = model->morphWeightCount;
        if (weightCount > 0) {
            VifPacketWriter::UnpackAt(&g_vifPacketWriter, model->morphWeights, weightCount << 2,
                                      (weightCount << 16) | VIF_UNPACK_V1_TO_BUFFER, outline->unpack->weights);
        }
        VifPacketWriter::UnpackV4(&g_vifPacketWriter, &color, 1, PART_OUTLINE_COLOR_ADDRESS);
        VifPacketWriter::Pad(&g_vifPacketWriter);
        VifPacketWriter::Close(&g_vifPacketWriter, tag);
        VifPacketWriter::Refs(&g_vifPacketWriter, outline->qwc, outline->packet);
    }
}
