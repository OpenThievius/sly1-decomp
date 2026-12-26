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
#include "vif_packet_writer.h"
#include "functions/heap.h"
#include "functions/material.h"
#include "functions/material_animator.h"
#include "functions/buffered_stream.h"
#include "placed_model_parts.h"
#include "model_part_request.h"
#include "class_id.h"
#include "gs_color.h"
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

// Where a pointer into a block points once the block has moved from start to to.
template <class T>
static inline T* MovedPointer(T* p, u8* start, u8* to)
{
    return (T*)((u8*)p + (to - start));
}

// Moves a pointer along with the block of size bytes that it points into, from start to to. One that points elsewhere,
// or a null p, is left alone.
template <class T>
static inline void FixMovedPointer(T** p, u32 size, u8* start, u8* to)
{
    if (p) {
        u8* v = (u8*)*p;
        if (v >= start && v < start + size) {
            *p = MovedPointer(*p, start, to);
        }
    }
}

// Where a strip's packets were built, before they were copied to their own memory.
struct StripPacketStarts {
    u8* packets[STRIP_PACKET_COUNT];
};

// Moves a pointer into one of a strip's packets with the packet to its new place.
template <class T>
static inline void FixMovedStripPointer(T** p, ModelStrip* strip, s32 packet, const StripPacketStarts& starts)
{
    FixMovedPointer(p, strip->qwc[packet] * 16, starts.packets[packet], strip->packets[packet]);
}

// Moves the pointers an oscillated strip keeps into one of its packets with the packet. Another strip has none.
static inline void FixMovedOscillation(ModelPart* part, ModelStrip* strip, s32 packet, const StripPacketStarts& starts)
{
    StripOscillation* oscillation = strip->oscillation;
    if (!oscillation) {
        return;
    }
    FixMovedStripPointer(&oscillation->positions, strip, packet, starts);
    for (s32 i = 0; i < part->oscillated->frameCount; i++) {
        FixMovedStripPointer(&oscillation->positionFrameTags[i], strip, packet, starts);
        FixMovedStripPointer(&oscillation->texCoordFrameTags[i], strip, packet, starts);
        FixMovedStripPointer(&oscillation->vertexTerms[i], strip, packet, starts);
    }
}

// Moves a pointer into a copied strip's packet, which was at start, to the copy.
template <class T>
static inline void FixCopiedStripPointer(T** p, ModelStrip* strip, s32 packet, u8* start)
{
    FixMovedPointer(p, strip->qwc[packet] * 16, start, strip->packets[packet]);
}

// Moves the pointers a copied strip's oscillation keeps into one of its packets, which was at start, to the copy. It
// takes every frame there is room for.
static inline void FixCopiedOscillation(ModelStrip* strip, s32 packet, u8* start)
{
    FixCopiedStripPointer(&strip->oscillation->positions, strip, packet, start);
    for (s32 i = 0; i < STRIP_OSCILLATION_FRAME_CAPACITY; i++) {
        FixCopiedStripPointer(&strip->oscillation->positionFrameTags[i], strip, packet, start);
        FixCopiedStripPointer(&strip->oscillation->texCoordFrameTags[i], strip, packet, start);
        FixCopiedStripPointer(&strip->oscillation->vertexTerms[i], strip, packet, start);
    }
}

// A near-black.
WordColor g_defaultOutlineColor(0x80101010);
s32 g_unusedOutlineWord = 1; // unused

// The room a packet is built in before it is copied, in quadwords: a strip's or an outline's, a part's chain, and the GS
// data of an outline.
#define MODEL_PACKET_SCRATCH_QWORDS 1024
#define PART_CHAIN_SCRATCH_QWORDS 4096
#define OUTLINE_GIF_SCRATCH_QWORDS 8

// The quadwords of a bone's matrix.
#define BONE_MATRIX_QWORDS 4

// An outline's packet in a batch buffer (quadword addresses, src/vu/particle_outline.vsm): its header, the GS state, the
// color that ends it (not in the packet: DrawModelPart or the part's own chain sends it), the morph weight's index, the
// two buffers the edge program writes an edge's two lines to by turns, and the vertices.
#define OUTLINE_VU_HEADER_ADDR 0x16
#define OUTLINE_VU_STATE_ADDR 0x18
#define OUTLINE_VU_COLOR_ADDR 0x1A
#define OUTLINE_VU_MORPH_INDEX_ADDR 0x1D
#define OUTLINE_VU_FIRST_LINES_ADDR 0x1B
#define OUTLINE_VU_SECOND_LINES_ADDR 0x23
#define OUTLINE_VU_VERTICES_ADDR 0x2B
#define OUTLINE_LINE_QWORDS 4
#define MODEL_ALPHA_HALF 0x40

// StripUnpackHeader::litScale for a strip's greatest, 255.
#define STRIP_LIT_SCALE_MAX 0x7FA6
// The room an outline's packet is given for each morph weight, in quadwords.
#define OUTLINE_MORPH_SCRATCH_QWORDS 128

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

// Reads the record of an oscillated part and puts it on the model's list.
static inline void ReadOscillatedPart(BufferedStream* stream, PlacedObjectModel* self, ModelPart* part, PlacedObject* owner)
{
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
}

// Reads a part's fade by how squarely the camera sees it.
static inline void ReadAngleFade(BufferedStream* stream, ModelPart* part)
{
    part->angleFade = (ModelPartAngleFade*)AllocateFrontMemory(sizeof(ModelPartAngleFade));
    ReadStreamVector3(stream, &part->angleFade->axis);
    ReadStreamVector4(stream, &part->angleFade->cubic);
}

// Reads the optional fields of a part that its flags (ModelPartReadFlag bits) say follow.
static inline void ReadPartOptions(BufferedStream* stream, s32 flags, PlacedObjectModel* self, ModelPart* part,
                                   ModelPartState* state, PlacedObject* owner)
{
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
        ReadAngleFade(stream, part);
    } else {
        part->angleFade = NULL;
    }
    if (flags & MODEL_PART_IS_OSCILLATED) {
        ReadOscillatedPart(stream, self, part, owner);
    } else {
        part->oscillated = NULL;
    }
}

// Allocates an array in back memory.
template <class T>
static inline T* AllocateBackArray(s32 count)
{
    return (T*)AllocateBackMemory(count * sizeof(T));
}

// Reads an array from the stream.
template <class T>
static inline void ReadStreamArray(BufferedStream* stream, s32 count, T* items)
{
    ReadStreamBytes(stream, count * sizeof(T), items);
}

// Reads the ids of the objects a model's bones follow, and makes room for the bones.
static inline void ReadModelBones(PlacedObjectModel* self, BufferedStream* stream)
{
    self->boneCount = ReadStreamU8(stream);
    self->bones = (ModelBone*)AllocateZeroedFrontMemory(self->boneCount * sizeof(ModelBone));
    self->boneIds = (s32*)AllocateZeroedFrontMemory(self->boneCount * sizeof(s32));
    for (s32 n = 0; n < self->boneCount; n++) {
        self->boneIds[n] = ReadStreamS16(stream);
    }
}

// Reads a model's morph weights, and keeps them as its defaults too.
static inline void ReadModelMorphWeights(PlacedObjectModel* self, BufferedStream* stream)
{
    self->morphWeightCount = ReadStreamU8(stream);
    self->morphWeights = (f32*)AllocateZeroedFrontMemory(self->morphWeightCount * sizeof(f32));
    ReadStreamBytes(stream, self->morphWeightCount * sizeof(f32), self->morphWeights);
    self->defaultMorphWeights = (f32*)CopyToFrontMemory(self->morphWeightCount * sizeof(f32), self->morphWeights);
}

// Gives a part that is not a copy its defaults.
static inline void InitModelPart(ModelPart* part, ModelPartState* state, s32 skinned)
{
    part->outerFadeDistance = DEFAULT_OUTER_FADE_DISTANCE;
    part->innerFadeDistance = DEFAULT_INNER_FADE_DISTANCE;
    part->sortDepth = MODEL_PART_SORT_BY_DISTANCE;
    part->fogStrength = 1.0f;
    part->radiusScale = 1.0f;
    part->skinned = skinned;
    state->fade = 1.0f;
}

// Makes a part a copy of an earlier one, at another place.
static inline void ReadCopiedPart(PlacedObjectModel* self, BufferedStream* stream, ModelPart* part, ModelPartState* state)
{
    s32 sourceIndex = ReadStreamS16(stream);
    *part = self->parts[sourceIndex];
    *state = self->partStates[sourceIndex];
    part->matrix = (Mat4A*)AllocateFrontMemory(sizeof(Mat4A));
    ReadStreamMatrix4(stream, part->matrix);
}

// Copies an outline's packet to its own memory, with the packet copies added for it since there were firstCopy.
static inline void KeepOutlinePacket(ModelOutline* outline, VifWriter* packet, s32 firstCopy)
{
    u8* start;
    DetachPacketBufferCopy(packet, &outline->qwc, &start, &outline->packet, PACKET_MEMORY_MODEL);
    RebasePacketCopies(firstCopy, outline->qwc * 16, start, outline->packet);
    outline->unpack = MovedPointer(outline->unpack, start, outline->packet);
}

// Asks a part's animator, if it has one, where to keep the points of a strip (StripOutputs).
static inline void GetStripOutputs(PlacedObjectModel* self, ModelPart* part, ModelStrip* strip, StripOutputs* outputs)
{
    MaterialAnimator* anim = part->animator;
    if (anim && anim->methods->getOutputs) {
        anim->methods->getOutputs(anim, outputs, self, part, strip);
    }
}

// Reads the bones a strip or an outline is skinned to.
template <class T>
static inline void ReadMeshBones(BufferedStream* stream, T* mesh)
{
    mesh->boneCount = ReadStreamU8(stream);
    for (s32 n = 0; n < mesh->boneCount; n++) {
        mesh->bones[n] = ReadStreamU8(stream);
    }
}

// Reads the positions or the normals of the morph targets into back memory: their count, then the vectors.
static inline void ReadMorphVectors(BufferedStream* stream, Vec3** vectors)
{
    s32 count = ReadStreamU16(stream);
    Vec3* list = AllocateBackArray<Vec3>(count);
    *vectors = list;
    ReadStreamArray(stream, count, list);
}

// Reads an object's model from the level stream and builds its packets. A part starts with
// ModelPartReadFlag bits, which say what else is there; a part may be a copy of an earlier one at
// another place.
void ReadPlacedObjectModel(PlacedObjectModel* self, BufferedStream* stream, PlacedObject* owner)
{
    self->animatorCount = 0;
    s32 defaultSkinned = ReadStreamU8(stream);
    s32 unusedByte = ReadStreamU8(stream);
    ReadModelBones(self, stream);
    ReadModelMorphWeights(self, stream);
    self->partCount = ReadStreamU16(stream);
    self->parts = (ModelPart*)AllocateZeroedFrontMemory(self->partCount * sizeof(ModelPart));
    self->partStates = (ModelPartState*)AllocateZeroedFrontMemory(self->partCount * sizeof(ModelPartState));
    for (s32 i = 0; i < self->partCount; i++) {
        ModelPart* part = &self->parts[i];
        ModelPartState* state = &self->partStates[i];
        s32 j;
        s32 batchIndex;
        s32 flags = ReadStreamU16(stream);
        if (flags & MODEL_PART_COPIES_PART) {
            ReadCopiedPart(self, stream, part, state);
        } else {
            InitModelPart(part, state, defaultSkinned);
        }
        ReadPartOptions(stream, flags, self, part, state, owner);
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
            batchIndex = 0;
            part->stripCount = ReadStreamU16(stream);
            part->strips = (ModelStrip*)AllocateZeroedFrontMemory(part->stripCount * sizeof(ModelStrip));
            state->strips = (StripDrawCache*)AllocateZeroedFrontMemory(part->stripCount * sizeof(StripDrawCache));
            for (j = 0; j < part->stripCount; j++) {
                ModelStrip* strip = &part->strips[j];
                StripDrawCache* stripCache = &state->strips[j];
                PushBackMemoryMark();
                ReadStreamVector3(stream, &strip->pos);
                strip->radius = ReadStreamFloat(stream);
                Vec3* positions;
                Vec3* normals;
                u8 (*tints)[4];
                MeshUv* uvs;
                s32 positionCount = ReadStreamU8(stream);
                s32 normalCount = ReadStreamU8(stream);
                s32 tintCount = ReadStreamU8(stream);
                s32 uvCount = ReadStreamU8(stream);
                s32 vertexCount = ReadStreamU8(stream);
                AlignStreamPosition(stream, 4);
                positions = AllocateBackArray<Vec3>(positionCount);
                ReadStreamArray(stream, positionCount, positions);
                normals = AllocateBackArray<Vec3>(normalCount);
                ReadStreamArray(stream, normalCount, normals);
                tints = AllocateBackArray<u8[4]>(tintCount);
                ReadStreamArray(stream, tintCount, tints);
                uvs = AllocateBackArray<MeshUv>(uvCount);
                ReadStreamArray(stream, uvCount, uvs);
                VertexRefs* refs = AllocateBackArray<VertexRefs>(vertexCount);
                ReadStreamArray(stream, vertexCount, refs);
                Material* material = &g_materials[ReadStreamU16(stream)];
                strip->material = material;
                strip->litScale = ReadStreamU8(stream);
                ReadMeshBones(stream, strip);
                s32 weightCount = strip->boneCount * positionCount;
                f32* weights = AllocateBackArray<f32>(weightCount);
                ReadStreamArray(stream, weightCount, weights);
                MorphTargetIndices* morphTargets;
                Vec3* morphPositions;
                Vec3* morphNormals;
                if (self->morphWeightCount) {
                    ReadMorphVectors(stream, &morphPositions);
                    ReadMorphVectors(stream, &morphNormals);
                    morphTargets = AllocateBackArray<MorphTargetIndices>(self->morphWeightCount);
                    for (s32 weight = 0; weight < self->morphWeightCount; weight++) {
                        MorphTargetIndices* target = &morphTargets[weight];
                        target->pos = AllocateBackArray<u16>(vertexCount);
                        ReadStreamArray(stream, vertexCount, target->pos);
                        target->nrm = AllocateBackArray<u16>(vertexCount);
                        ReadStreamArray(stream, vertexCount, target->nrm);
                    }
                }
                VifWriter packets[STRIP_PACKET_COUNT];
                s32 firstCopy = g_packetCopyCount;
                for (s32 n = 0; n < STRIP_PACKET_COUNT; n++) {
                    AllocateBackPacketBuffer(&packets[n], MODEL_PACKET_SCRATCH_QWORDS);
                }
                StripOutputs outputs;
                GetStripOutputs(self, part, strip, &outputs);
                switch (material->kind) {
                case MATERIAL_KIND_UNLIT:
                case MATERIAL_KIND_VOLUME:
                case MATERIAL_KIND_RENDER_TO_TEXTURE:
                case MATERIAL_KIND_SKY:
                case MATERIAL_KIND_OVERLAY:
                case MATERIAL_KIND_WARP_PAGE:
                case MATERIAL_KIND_DEST_ALPHA_MASK:
                case MATERIAL_KIND_DEST_ALPHA_BLEND:
                    BuildStripMeshPacket(self, part, batchIndex++, strip, material, positions, normals, tints, uvs,
                                         vertexCount, refs, morphTargets, morphPositions, morphNormals, weights, packets,
                                         &outputs);
                    break;
                case MATERIAL_KIND_LIT:
                    BuildLitStripMeshPacket(self, part, unusedByte, batchIndex++, strip, material, positions, normals,
                                            tints, uvs, vertexCount, refs, morphTargets, morphPositions, morphNormals,
                                            weights, packets, &outputs);
                    break;
                }
                StripPacketStarts starts;
                for (s32 n = 0; n < STRIP_PACKET_COUNT; n++) {
                    if (packets[n].cur != packets[n].begin) {
                        DetachPacketBufferCopy(&packets[n], &strip->qwc[n], &starts.packets[n], &strip->packets[n],
                                               PACKET_MEMORY_MODEL);
                        RebasePacketCopies(firstCopy, strip->qwc[n] * 16, starts.packets[n], strip->packets[n]);
                        FixMovedStripPointer(outputs.points, strip, n, starts);
                        FixMovedStripPointer(outputs.coords, strip, n, starts);
                        FixMovedOscillation(part, strip, n, starts);
                    }
                }
                strip->unpack = MovedPointer(strip->unpack, starts.packets[STRIP_PACKET_POSITIONS],
                                                strip->packets[STRIP_PACKET_POSITIONS]);
                BuildStripLightingPackets(part, strip, stripCache);
                PopBackMemoryMark();
            }
            part->outlineCount = ReadStreamU16(stream);
            part->outlines = (ModelOutline*)AllocateZeroedFrontMemory(part->outlineCount * sizeof(ModelOutline));
            for (s32 outlineIndex = 0; outlineIndex < part->outlineCount; outlineIndex++) {
                ModelOutline* outline = &part->outlines[outlineIndex];
                PushBackMemoryMark();
                s32 positionCount = ReadStreamU8(stream);
                Vec3* positions = AllocateBackArray<Vec3>(positionCount);
                ReadStreamArray(stream, positionCount, positions);
                s32 edgeCount = ReadStreamU8(stream);
                OutlineEdge* edges = AllocateBackArray<OutlineEdge>(edgeCount);
                ReadStreamArray(stream, edgeCount, edges);
                ReadMeshBones(stream, outline);
                s32 weightCount = outline->boneCount * positionCount;
                f32* weights = AllocateBackArray<f32>(weightCount);
                ReadStreamArray(stream, weightCount, weights);
                MorphTargetIndices* morphTargets;
                Vec3* morphPositions;
                if (self->morphWeightCount) {
                    ReadMorphVectors(stream, &morphPositions);
                    morphTargets = AllocateBackArray<MorphTargetIndices>(self->morphWeightCount);
                    for (s32 weight = 0; weight < self->morphWeightCount; weight++) {
                        MorphTargetIndices* target = &morphTargets[weight];
                        target->pos = AllocateBackArray<u16>(positionCount);
                        ReadStreamArray(stream, positionCount, target->pos);
                        target->nrm = NULL;
                    }
                }
                VifWriter packet;
                s32 firstCopy = g_packetCopyCount;
                AllocateBackPacketBuffer(&packet, self->morphWeightCount * OUTLINE_MORPH_SCRATCH_QWORDS
                                                      + MODEL_PACKET_SCRATCH_QWORDS);
                BuildOutlinePacket(self, batchIndex++, outline, positionCount, positions, edgeCount, edges, morphTargets,
                                   morphPositions, weights, &packet);
                KeepOutlinePacket(outline, &packet, firstCopy);
                PopBackMemoryMark();
            }
        }
    }
    CollectModelAnimators(self);
}

// The quadwords of the headers, each four halfwords unpacked.
#define STRIP_HEADER_QUADS (sizeof(StripUnpackHeader) / (4 * sizeof(u16)))
#define OUTLINE_HEADER_QUADS (sizeof(OutlineUnpackHeader) / (4 * sizeof(u16)))

// By the number of bones a vertex is weighted to: the STMASK that fills the fields past its weights from the row
// register (two bits a field, 01 for the row), which holds zeros, and the UNPACK format of the weights.
#define BONE_WEIGHT_STMASKS { 0, 0x54545454, 0x50505050, 0x40404040, 0 }
#define BONE_WEIGHT_FORMATS { -1, VIF_UNPACK_S_32, VIF_UNPACK_V2_32, VIF_UNPACK_V3_32, VIF_UNPACK_V4_32 }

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

// Sets the row register to zeros.
static inline void WriteZeroStrow(VifWriter* writer)
{
    u32 zeros[4];
    FillMemory(zeros, 0, sizeof(zeros));
    WriteVifStrow(writer, zeros);
}

// Adds one line of an outline edge, drawn under the depth and alpha test given. The edge program fills in its ends.
static inline void AddOutlineLine(GifWriter* gif, s32 prim, u64 test)
{
    BeginGifTag(gif, prim, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(gif, GS_TEST_1, test);
    AddGifXyzfEntry(gif, 0, 0, 0, 0);
    AddGifXyzfEntry(gif, 0, 0, 0, 0);
}

// Writes the tag and TEST_1 write of an edge's two lines to one of the edge program's buffers.
static inline void WriteOutlineLines(VifWriter* writer, GifWriter* gif, s32 address)
{
    WriteVifUnpack(writer, VIF_UNPACK_V4_32, 2, gif->begin, address);
    WriteVifUnpack(writer, VIF_UNPACK_V4_32, 2, gif->begin + OUTLINE_LINE_QWORDS * 16, address + OUTLINE_LINE_QWORDS);
}

// Builds the packet of an outline, the ink line drawn along the part's silhouette
// (src/vu/particle_outline.vsm). The microprogram draws each edge between a face toward the camera and one away
// twice: blended and antialiased where it is in front, then depth only.
void BuildOutlinePacket(PlacedObjectModel* self, s32 batchIndex, ModelOutline* outline, s32 vertexCount, Vec3* positions,
                        s32 edgeCount, OutlineEdge* edges, MorphTargetIndices* morphTargets, Vec3* morphPositions,
                        f32* weights, VifWriter* writer)
{
    static s32 stmasks[] = BONE_WEIGHT_STMASKS;
    static s32 formats[] = BONE_WEIGHT_FORMATS;

    ReserveVifUnpack(writer, VIF_UNPACK_V4_16, OUTLINE_HEADER_QUADS, OUTLINE_VU_HEADER_ADDR, NULL, &outline->unpack);
    FillMemory(outline->unpack, 0, sizeof(OutlineUnpackHeader));
    // The state packet: normal blending, then the color, whose quadword the copy leaves out.
    GifWriter gif;
    AllocateBackPacketBuffer(&gif, OUTLINE_GIF_SCRATCH_QWORDS);
    BeginGifTag(&gif, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&gif, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRegisterWrite(&gif, GS_RGBAQ,
                        GS_RGBAQ_BITS(g_defaultOutlineColor.r, g_defaultOutlineColor.g, g_defaultOutlineColor.b,
                                      g_defaultOutlineColor.a, 1));
    gif.Close(1);
    WriteVifUnpack(writer, VIF_UNPACK_V4_32, 2, gif.begin, OUTLINE_VU_STATE_ADDR);
    RewindPacketBuffer(&gif);
    // An edge's two lines: antialiased and blended, then depth only.
    AddOutlineLine(&gif, GS_PRIM_LINE | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS,
                   GS_TEST(0, GS_ATEST_NEVER, 0, GS_AFAIL_KEEP, 0, 0, 1, GS_ZTEST_GREATER));
    gif.Close(0);
    AddOutlineLine(&gif, GS_PRIM_LINE, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_DEPTH_ONLY, 0, 0, 1, GS_ZTEST_GREATER));
    gif.Close(1);
    WriteOutlineLines(writer, &gif, OUTLINE_VU_FIRST_LINES_ADDR);
    WriteOutlineLines(writer, &gif, OUTLINE_VU_SECOND_LINES_ADDR);

    s32 offset = OUTLINE_VU_VERTICES_ADDR;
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
        WriteVifStmask(writer, stmasks[outline->boneCount]);
        WriteVifUnpack(writer, formats[outline->boneCount], vertexCount, weights, outline->unpack->weights);
        WriteVifStmask(writer, 0);
    }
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
    // The edges go over any morph weights and displacements, which the vertices have been moved by already
    outline->unpack->edges = offset;
    outline->unpack->edgesEnd = offset + edgeCount;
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

// The vertices rounded up to whole groups of four (NormalGroup).
static inline s32 AlignToNormalGroup(s32 vertexCount)
{
    return ALIGN_UP(vertexCount, 4);
}

// Finds the cursor that animates a material: that of the part's animator, or else of the material's own. Null for none.
static inline MaterialCursor* FindMaterialCursor(ModelPart* part, Material* material)
{
    MaterialCursor* cursor = NULL;
    if (part->animator) {
        cursor = part->animator->methods->findCursor(part->animator, material);
    }
    if (cursor) {
        return cursor;
    }
    if (material->animator) {
        cursor = material->animator->methods->findCursor(material->animator, material);
    }
    return cursor;
}

// Writes the texture coordinate offsets a material's cursor scrolls, if it does, and starts the program that adds them.
static inline void WriteTexCoordOffsets(VifWriter* writer, MaterialCursor* cursor)
{
    if (cursor && (cursor->flags & MATERIAL_CURSOR_COORDS)) {
        s32 size;
        u8* coords;
        ReserveVifUnpack(writer, VIF_UNPACK_V2_32, 1, VERTEX_PACKET_PASS_PARAMS_ADDR, &size, &coords);
        AddTexCoordOffsetCopy(coords, size, cursor);
        WriteVifMscal(writer, g_texCoordOffsetProgram);
    }
}

// Writes the frames of an oscillated strip, each with room for the terms of its vertices (at offset) and the programs
// that take it. The oscillator fills in the frames' addresses as the part is attached to it, and later the terms.
static inline void WriteOscillatorFrames(VifWriter* writer, ModelPart* part, ModelStrip* strip, s32 vertexCount, s32 offset,
                                         s32 lit)
{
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
            WriteVifMscal(writer, lit ? g_litPositionOscillationProgram : g_unlitPositionOscillationProgram);
            WriteVifFlushE(writer);
        }
    }
}

// Writes the GS packet of one of a material's passes: a copy, made again when the cursor moves.
static inline void WriteMaterialPass(VifWriter* writer, Material* material, MaterialPass* pass, s32 offset, s32 vertexCount,
                                     MaterialCursor* cursor)
{
    s32 size;
    u8* data;
    ReserveVifUnpack(writer, VIF_UNPACK_V4_32, pass->frameQuadwords, offset, &size, &data);
    AddMaterialPassCopy(material, pass, data, size, vertexCount, cursor);
}

// Writes a vertex's position, with the fog term in w, which also says whether the vertex draws a triangle.
static inline void SetStripPosition(ModelPart* part, const VertexRefs* ref, const Vec3* positions, VifPoint*& out)
{
    out->v = positions[ref->pos];
    if (ref->flags >> VERTEX_REF_STRIP_START_SHIFT) {
        out->w = part->fogTerms[0] + VERTEX_W_NOT_DRAWN;
    } else {
        out->w = part->fogTerms[0] + VERTEX_W_DRAWN;
    }
}

// Gives a strip of an oscillated part the record of its pointers into the packets, with the vertex positions; the rest
// is filled in as the oscillator's frames are written.
static inline void AddStripOscillation(ModelStrip* strip, VifPoint*& positions)
{
    strip->oscillation = (StripOscillation*)AllocateZeroedFrontMemory(sizeof(StripOscillation));
    strip->oscillation->positions = (Vec4*)positions;
}

// Keeps the number of a strip's vertices and where their positions are, for an animator that asked (GetStripOutputs).
static inline void SetStripPointOutputs(StripOutputs* outputs, s32 count, VifPoint*& positions)
{
    if (outputs->count) {
        *outputs->count = count;
    }
    if (outputs->points) {
        *outputs->points = (StripPoint*)positions;
    }
}

// Sets the displacement of vertex i for a morph target: the target's position or normal less the vertex's own, own[index].
static inline void SetMorphDelta(Vec3*& deltas, s32 i, const Vec3& target, const Vec3* own, const u8& index)
{
    deltas[i].x = target.x - own[index].x;
    deltas[i].y = target.y - own[index].y;
    deltas[i].z = target.z - own[index].z;
}

// Builds the packet of an unlit strip: its header, the vertices, the bones' weights, the morph targets'
// displacements, the oscillator's frames, and the microprograms that take them in turn. The normals are not used.
void BuildStripMeshPacket(PlacedObjectModel* self, ModelPart* part, s32 batchIndex, ModelStrip* strip, Material* material,
                          Vec3* positions, Vec3* normals, u8 (*tints)[4], MeshUv* uvs, s32 vertexCount, VertexRefs* refs,
                          MorphTargetIndices* morphTargets, Vec3* morphPositions, Vec3* morphNormals, f32* weights,
                          VifWriter* writer, StripOutputs* outputs)
{
    static s32 stmasks[] = BONE_WEIGHT_STMASKS;
    static s32 formats[] = BONE_WEIGHT_FORMATS;

    // The packet of an oscillated part is a DMA chain of its own, as the oscillator's frames are sent by reference.
    if (part->oscillated) {
        BeginDmaTag(writer);
    }
    // The header the microprograms read: where each block of the batch starts in VU memory.
    ReserveVifUnpack(writer, VIF_UNPACK_V4_16, STRIP_HEADER_QUADS, VERTEX_PACKET_HEADER_ADDR, NULL, &strip->unpack);
    s32 offset = VERTEX_PACKET_ARRAYS_ADDR;
    FillMemory(strip->unpack, 0, sizeof(StripUnpackHeader));
    strip->unpack->arrayStride = VERTEX_PACKET_UNLIT_STRIDE;
    strip->unpack->arrayOffset = offset;
    offset += vertexCount * VERTEX_PACKET_UNLIT_STRIDE;
    strip->unpack->arraysEnd = offset;
    // The microprograms by the kind of material, and whether it has UVs and per-vertex tints.
    s32 hasUv;
    s32 tinted;
    u8* projectProgram;
    u8* finishProgram;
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
    Vec3* outTexCoords = NULL;
    // Each vertex is three quadwords (UV, color, position), written interleaved.
    WriteVifStcycl(writer, 1, VERTEX_PACKET_UNLIT_STRIDE);
    if (hasUv) {
        ReserveVifUnpack(writer, VIF_UNPACK_V3_32, vertexCount, strip->unpack->arrayOffset + UNLIT_VERTEX_TEX_COORD, NULL,
                         &outTexCoords);
    }
    VifPoint* outPositions;
    ReserveVifUnpack(writer, VIF_UNPACK_V4_32, vertexCount, strip->unpack->arrayOffset + UNLIT_VERTEX_POSITION, NULL,
                     &outPositions);
    WriteVifStcycl(writer, 1, 1);
    SetStripPointOutputs(outputs, vertexCount, outPositions);
    if (outputs->coords) {
        *outputs->coords = (StripCoord*)outTexCoords;
    }
    if (part->oscillated) {
        AddStripOscillation(strip, outPositions);
    }
    // The UVs (0 for none) and the positions.
    s32 i;
    VertexRefs* ref;
    for (i = 0; i < vertexCount; i++) {
        ref = &refs[i];
        if (hasUv) {
            if (ref->uv == VERTEX_REF_NONE) {
                outTexCoords->x = outTexCoords->y = 0.0f;
            } else {
                outTexCoords->x = uvs[ref->uv].u;
                outTexCoords->y = uvs[ref->uv].v;
            }
            outTexCoords->z = 1.0f;
            outTexCoords++;
        }
        SetStripPosition(part, ref, positions, outPositions);
        outPositions++;
    }
    // The texture coordinate offsets the material's cursor scrolls are added first.
    MaterialCursor* cursor = FindMaterialCursor(part, material);
    WriteStripPrologueMscal(batchIndex, writer);
    WriteTexCoordOffsets(writer, cursor);
    // Skinning: each vertex's bone weights.
    if (strip->boneCount > 0) {
        strip->unpack->boneMatrices = offset;
        offset += strip->boneCount * BONE_MATRIX_QWORDS;
        strip->unpack->weights = offset;
        offset += vertexCount;
        WriteZeroStrow(writer);
        WriteVifStmask(writer, stmasks[strip->boneCount]);
        f32* outWeights;
        ReserveVifUnpack(writer, formats[strip->boneCount], vertexCount, strip->unpack->weights, NULL, &outWeights);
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
                SetMorphDelta(deltas, i, morphPositions[targetIndices[i]], positions, ref->pos);
            }
            WriteVifMscal(writer, g_positionMorphProgram);
        }
    }
    // The oscillator's frames, whose addresses are filled in later (AttachPartToOscillator).
    if (strip->oscillation) {
        WriteOscillatorFrames(writer, part, strip, vertexCount, offset, 0);
        strip->unpack->weights = offset;
        offset += vertexCount;
    }
    WriteVifMscal(writer, projectProgram);
    // The colors: the material's, times the vertex's tint where it has one, halved.
    if (tinted) {
        WriteVifStcycl(writer, 1, VERTEX_PACKET_UNLIT_STRIDE);
        ReserveVifUnpack(writer, VIF_UNPACK_V4_8, vertexCount, strip->unpack->arrayOffset + UNLIT_VERTEX_COLOR, NULL,
                         &outColors);
        WriteVifStcycl(writer, 1, 1);
        for (i = 0; i < vertexCount; i++) {
            ref = &refs[i];
            s32 j;
            if ((ref->flags & VERTEX_REF_TINT_MASK) == VERTEX_REF_NO_TINT) {
                for (j = 0; j < 4; j++) {
                    outColors[j] = HalveColorLevel(material->color[j]);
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
        WriteMaterialPass(writer, material, source, offset, vertexCount, cursor);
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
void BuildLitStripMeshPacket(PlacedObjectModel* self, ModelPart* part, s32 unused, s32 batchIndex, ModelStrip* strip,
                             Material* material, Vec3* positions, Vec3* normals, u8 (*tints)[4], MeshUv* uvs,
                             s32 vertexCount, VertexRefs* refs, MorphTargetIndices* morphTargets, Vec3* morphPositions,
                             Vec3* morphNormals, f32* weights, VifWriter* packets, StripOutputs* outputs)
{
    static s32 stmasks[] = BONE_WEIGHT_STMASKS;
    static s32 formats[] = BONE_WEIGHT_FORMATS;

    // An oscillated part's third packet is a DMA chain of its own, as the oscillator's frames are sent by reference.
    if (part->oscillated) {
        BeginDmaTag(&packets[STRIP_PACKET_TEXTURES]);
    }
    part->lit = 1;
    // The header the microprograms read; a lit vertex is four quadwords, and a skinned part's
    // blocks are aligned to four vertices.
    VifWriter* positionWriter = &packets[STRIP_PACKET_POSITIONS];
    ReserveVifUnpack(positionWriter, VIF_UNPACK_V4_16, STRIP_HEADER_QUADS, VERTEX_PACKET_HEADER_ADDR, NULL,
                     &strip->unpack);
    s32 offset = VERTEX_PACKET_ARRAYS_ADDR;
    FillMemory(strip->unpack, 0, sizeof(StripUnpackHeader));
    strip->unpack->arrayStride = VERTEX_PACKET_LIT_STRIDE;
    strip->unpack->litScale = strip->litScale * STRIP_LIT_SCALE_MAX / 0xFF;
    strip->unpack->arrayOffset = offset;
    offset += vertexCount * VERTEX_PACKET_LIT_STRIDE;
    strip->unpack->arraysEnd = offset;
    if (strip->boneCount != 0 || self->morphWeightCount != 0) {
        part->skinned = 1;
    }
    if (part->skinned) {
        offset += (AlignToNormalGroup(vertexCount) - vertexCount) * VERTEX_PACKET_LIT_STRIDE;
    }
    strip->unpack->vertexScratch = offset;
    offset += vertexCount;
    // The first packet: the positions, then the bone weights and the morph targets' position deltas.
    WriteVifStcycl(positionWriter, 1, VERTEX_PACKET_LIT_STRIDE);
    VifPoint* outPositions;
    ReserveVifUnpack(positionWriter, VIF_UNPACK_V4_32, vertexCount, strip->unpack->arrayOffset + LIT_VERTEX_POSITION, NULL,
                     &outPositions);
    WriteVifStcycl(positionWriter, 1, 1);
    SetStripPointOutputs(outputs, vertexCount, outPositions);
    if (part->oscillated) {
        AddStripOscillation(strip, outPositions);
    }
    s32 i;
    VertexRefs* ref;
    for (i = 0; i < vertexCount; i++) {
        ref = &refs[i];
        SetStripPosition(part, ref, positions, outPositions);
        outPositions++;
    }
    WriteStripPrologueMscal(batchIndex, positionWriter);
    if (strip->boneCount > 0) {
        strip->unpack->boneMatrices = offset;
        offset += strip->boneCount * BONE_MATRIX_QWORDS;
        strip->unpack->weights = offset;
        offset += vertexCount;
        WriteZeroStrow(positionWriter);
        WriteVifStmask(positionWriter, stmasks[strip->boneCount]);
        f32* outWeights;
        ReserveVifUnpack(positionWriter, formats[strip->boneCount], vertexCount, strip->unpack->weights, NULL,
                         &outWeights);
        WriteVifStmask(positionWriter, 0);
        for (i = 0; i < vertexCount; i++) {
            ref = &refs[i];
            for (s32 j = 0; j < strip->boneCount; j++) {
                *outWeights++ = weights[ref->pos * strip->boneCount + j];
            }
        }
        WriteVifMscal(positionWriter, g_skinWeightProgram);
    }
    if (self->morphWeightCount != 0) {
        strip->unpack->weights = offset;
        offset += self->morphWeightCount;
        for (s32 k = 0; k < self->morphWeightCount; k++) {
            WriteVifUnpack(positionWriter, VIF_UNPACK_S_32, 1, &k, VERTEX_PACKET_PASS_PARAMS_ADDR);
            Vec3* deltas;
            ReserveVifUnpack(positionWriter, VIF_UNPACK_V3_32, vertexCount, strip->unpack->vertexScratch, NULL, &deltas);
            u16* targetIndices = morphTargets[k].pos;
            for (i = 0; i < vertexCount; i++) {
                ref = &refs[i];
                SetMorphDelta(deltas, i, morphPositions[targetIndices[i]], positions, ref->pos);
            }
            WriteVifMscal(positionWriter, g_positionMorphProgram);
            WriteVifFlushE(positionWriter);
        }
    }
    // The second packet: the normals (in groups of four vertices, one coordinate to a quadword, when skinned
    // without bones or morphs) and the colors, with the morph targets' normal deltas.
    VifWriter* normalWriter = &packets[STRIP_PACKET_NORMALS];
    WriteVifStcycl(normalWriter, 1, VERTEX_PACKET_LIT_STRIDE);
    NormalGroup* normalGroups;
    VifPoint* outNormals;
    if (part->skinned && strip->boneCount == 0 && self->morphWeightCount == 0) {
        ReserveVifUnpack(normalWriter, VIF_UNPACK_V4_32, AlignToNormalGroup(vertexCount),
                         strip->unpack->arrayOffset + LIT_VERTEX_NORMAL, NULL, &normalGroups);
        outNormals = NULL;
    } else {
        ReserveVifUnpack(normalWriter, VIF_UNPACK_V4_32, vertexCount, strip->unpack->arrayOffset + LIT_VERTEX_NORMAL, NULL,
                         &outNormals);
        normalGroups = NULL;
    }
    u8* outColors;
    ReserveVifUnpack(normalWriter, VIF_UNPACK_V4_8, vertexCount, strip->unpack->arrayOffset + LIT_VERTEX_COLOR, NULL,
                     &outColors);
    WriteVifStcycl(normalWriter, 1, 1);
    if (strip->boneCount > 0) {
        WriteVifMscal(normalWriter, g_litSkinWeightProgram);
    }
    if (self->morphWeightCount > 0) {
        for (s32 k = 0; k < self->morphWeightCount; k++) {
            if (k > 0) {
                WriteVifFlushE(normalWriter);
            }
            Vec3* normalDeltas;
            ReserveVifUnpack(normalWriter, VIF_UNPACK_V3_32, vertexCount, strip->unpack->vertexScratch, NULL,
                             &normalDeltas);
            u16* targetIndices = morphTargets[k].nrm;
            for (i = 0; i < vertexCount; i++) {
                ref = &refs[i];
                SetMorphDelta(normalDeltas, i, morphNormals[targetIndices[i]], normals, ref->nrm);
            }
            WriteVifMscal(normalWriter, g_normalMorphProgram);
        }
        WriteVifMscal(normalWriter, g_normalizeNormalsProgram);
    }
    WriteVifMscal(normalWriter, g_startLightingProgram);
    // The colors as in an unlit strip; each normal carries the color's brightness in w.
    for (i = 0; i < vertexCount; i++) {
        ref = &refs[i];
        s32 j;
        if ((ref->flags & VERTEX_REF_TINT_MASK) == VERTEX_REF_NO_TINT) {
            for (j = 0; j < 4; j++) {
                outColors[j] = HalveColorLevel(material->color[j]);
            }
        } else {
            for (j = 0; j < 4; j++) {
                outColors[j] = TintHalved(material->color[j], tints[ref->flags & VERTEX_REF_TINT_MASK][j]);
            }
        }
        if (outNormals) {
            if (ref->nrm == VERTEX_REF_NONE) {
                outNormals->v.x = outNormals->v.y = outNormals->v.z = 0.0f;
            } else {
                outNormals->v = normals[ref->nrm];
            }
            outNormals->w = (outColors[0] + outColors[1] + outColors[2]) * (1.0f / 3.0f);
            outNormals++;
        }
        outColors += 4;
    }
    if (normalGroups) {
        for (i = 0; i < vertexCount; i += 4) {
            for (s32 j = 0; j < 4; j++) {
                if (i + j < vertexCount) {
                    normalGroups->x[j] = normals[refs[i + j].nrm].x;
                    normalGroups->y[j] = normals[refs[i + j].nrm].y;
                    normalGroups->z[j] = normals[refs[i + j].nrm].z;
                } else {
                    normalGroups->x[j] = normalGroups->y[j] = normalGroups->z[j] = 0.0f;
                }
            }
            FillMemory(normalGroups->w, 0, sizeof(normalGroups->w));
            normalGroups++;
        }
    }
    // The third packet: the UVs, the cursor's texture coordinate offsets, the oscillator's frames and the GS
    // packets of the material's passes.
    VifWriter* textureWriter = &packets[STRIP_PACKET_TEXTURES];
    WriteVifStcycl(textureWriter, 1, VERTEX_PACKET_LIT_STRIDE);
    Vec3* outTexCoords;
    ReserveVifUnpack(textureWriter, VIF_UNPACK_V3_32, vertexCount, strip->unpack->arrayOffset + LIT_VERTEX_TEX_COORD, NULL,
                     &outTexCoords);
    WriteVifStcycl(textureWriter, 1, 1);
    if (outputs->coords) {
        *outputs->coords = (StripCoord*)outTexCoords;
    }
    for (i = 0; i < vertexCount; i++) {
        ref = &refs[i];
        if (ref->uv == VERTEX_REF_NONE) {
            outTexCoords->x = outTexCoords->y = 0.0f;
        } else {
            outTexCoords->x = uvs[ref->uv].u;
            outTexCoords->y = uvs[ref->uv].v;
        }
        outTexCoords->z = 1.0f;
        outTexCoords++;
    }
    MaterialCursor* cursor = FindMaterialCursor(part, material);
    WriteTexCoordOffsets(textureWriter, cursor);
    if (strip->oscillation) {
        WriteOscillatorFrames(textureWriter, part, strip, vertexCount, offset, 1);
        strip->unpack->weights = offset;
        offset += vertexCount;
    }
    WriteVifMscal(textureWriter, g_litBatchProjectProgram);
    s32 slot = 0;
    for (s32 pass = 0; pass < material->passCount; pass++) {
        MaterialPass* source = &material->passes[pass];
        WriteMaterialPass(textureWriter, material, source, offset, vertexCount, cursor);
        strip->unpack->frameOffsets[slot++] = offset;
        offset += source->frameQuadwords;
    }
    if (part->oscillated) {
        CloseDmaTag(textureWriter);
        AddDmaReturnTag(textureWriter);
    }
}

// Builds the two packets that give a lit strip of a part that is not skinned the lighting kept in its
// cache (CaptureStaticLighting fills in the colors): the base colors, and the lights' layers.
void BuildStripLightingPackets(ModelPart* part, ModelStrip* strip, StripDrawCache* packets)
{
    if (strip->material->kind != MATERIAL_KIND_LIT || part->skinned) {
        return;
    }
    VifWriter writer;
    s32 vertexCount = (strip->unpack->arraysEnd - strip->unpack->arrayOffset) / VERTEX_PACKET_LIT_STRIDE;
    // The colors and the four VIF codes around them, a word each, rounded up to a quadword.
    AllocateFrontPacketBuffer(&writer, (vertexCount + 4 + 3) / 4, PACKET_MEMORY_LIGHT_CACHE);
    WriteVifStcycl(&writer, 1, VERTEX_PACKET_LIT_STRIDE);
    ReserveVifUnpack(&writer, VIF_UNPACK_V4_8, vertexCount, strip->unpack->arrayOffset + LIT_VERTEX_COLOR, NULL,
                     &packets->baseColors);
    WriteVifStcycl(&writer, 1, 1);
    WriteVifMscal(&writer, g_litBatchFinishProgram);
    DetachPacketBuffer(&writer, &packets->baseColorQwc, &packets->baseColorPacket);
    // Two colors a vertex, its light and its accumulated light, and five VIF codes, rounded up to quadwords
    AllocateFrontPacketBuffer(&writer, (2 * vertexCount + 5 + 3) / 4, PACKET_MEMORY_LIGHT_CACHE);
    WriteVifStcycl(&writer, 1, VERTEX_PACKET_LIT_STRIDE);
    ReserveVifUnpack(&writer, VIF_UNPACK_V4_8, vertexCount, strip->unpack->arrayOffset + LIT_VERTEX_LIGHT, NULL,
                     &packets->lightColors);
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
        Oscillator* oscillator = (Oscillator*)FindNearestObjectEvenUnattached(object, oscillated->oscillatorId);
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
// stay shared unless one is oscillated or has an animator that keeps a cursor for each copy.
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

// Whether a part's animator keeps a cursor for each copy of the model.
static inline s32 IsPartAnimatedPerInstance(ModelPart* part)
{
    return part->animator && (part->animator->cursor.flags & MATERIAL_CURSOR_PER_INSTANCE);
}

// Whether the packet copies added since there were copiesBefore have one at the same place as copy.
static inline s32 HasNewPacketCopy(s32 copiesBefore, PacketCopy* copy)
{
    s32 found = 0;
    for (s32 i = copiesBefore; i < g_packetCopyCount; i++) {
        PacketCopy* added = &g_packetCopies[i];
        if (added->dstAddr == copy->dstAddr) {
            found = 1;
            break;
        }
    }
    return found;
}

// Gives a copied part its own animator, and adds the packet copies the animator changes again for its cursor.
static inline void CopyPartAnimator(ModelPart* part)
{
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

// Finds the pass of a strip's material that a packet copy was made from, or null.
static inline MaterialPass* FindCopiedPass(ModelStrip* strip, PacketCopy* copy)
{
    MaterialPass* found = NULL;
    for (s32 i = 0; i < strip->material->passCount; i++) {
        MaterialPass* pass = &strip->material->passes[i];
        u8* begin = (u8*)pass->frames;
        u8* end = begin + strip->material->frameCount * pass->frameQuadwords * 16;
        if (copy->source >= begin && copy->source < end) {
            found = pass;
            break;
        }
    }
    return found;
}

// Adds again, once each, the packet copies that write into a strip's old packet (begin to end), of the copiesBefore
// there were before the part was copied. RebasePacketCopies then points them at the new packet.
static inline void AddOwnPacketCopies(ModelStrip* strip, s32 copiesBefore, u8* begin, u8* end)
{
    for (s32 i = 0; i < copiesBefore; i++) {
        PacketCopy* oldCopy = &g_packetCopies[i];
        if (oldCopy->dstAddr >= begin && oldCopy->dstAddr < end && !HasNewPacketCopy(copiesBefore, oldCopy)) {
            MaterialPass* pass = FindCopiedPass(strip, oldCopy);
            AddMaterialPassCopy(strip->material, pass, oldCopy->dstAddr, oldCopy->size, oldCopy->vertexCount, NULL);
        }
    }
}

// Gives a strip its own copy of one of its packets.
// Bug: copies the strip's oscillation again for each packet, and only the last copy is used.
static inline void CopyStripPacket(ModelStrip* strip, s32 packet, s32 oscillated, s32 copiesBefore)
{
    u8* old = strip->packets[packet];
    s32 size = strip->qwc[packet] * 16;
    strip->packets[packet] = (u8*)CopyToFrontMemory(size, old);
    AddOwnPacketCopies(strip, copiesBefore, old, old + size);
    RebasePacketCopies(copiesBefore, size, old, strip->packets[packet]);
    if (oscillated) {
        strip->oscillation = (StripOscillation*)CopyToFrontMemory(sizeof(StripOscillation), strip->oscillation);
        FixCopiedOscillation(strip, packet, old);
    }
}

// Gives a copied part its own cache and, when it is oscillated or its animator keeps a cursor for each copy, its
// own strips, animator and packets.
void CopyModelPart(PlacedObjectModel* owner, ModelPart* part, ModelPartState* state)
{
    state->strips = (StripDrawCache*)CopyToFrontMemory(part->stripCount * sizeof(StripDrawCache), state->strips);
    if (part->animator) {
        owner->animatorCount++;
    }
    s32 animated = IsPartAnimatedPerInstance(part);
    s32 oscillated = part->oscillated != NULL;
    s32 copiesBefore;
    if (animated || oscillated) {
        copiesBefore = g_packetCopyCount;
        part->strips = (ModelStrip*)CopyToFrontMemory(part->stripCount * sizeof(ModelStrip), part->strips);
        if (part->animator) {
            CopyPartAnimator(part);
        }
    }
    for (s32 i = 0; i < part->stripCount; i++) {
        ModelStrip* strip = &part->strips[i];
        StripDrawCache* stripCache = &state->strips[i];
        if (animated || oscillated) {
            for (s32 j = 0; j < STRIP_PACKET_COUNT; j++) {
                if (strip->packets[j]) {
                    CopyStripPacket(strip, j, oscillated, copiesBefore);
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

// The updateLinkConstraint method: poses the two-bone chain an object is a bone of, when that is due again.
void UpdateLinkConstraint(PlacedObject* self)
{
    LinkRecord* link = self->linkRecord;
    if (link && (link->flags & LINK_CHAIN_SEGMENT) && link->chainDirty) {
        SolveTwoBoneChain(link->chainOwner);
    }
}

// The updateBoneMatrices method: works out each bone's matrix from the pose the model was bound in to where its
// object is now, in the model's space. A bone with a draw matrix of its own is measured against transform (null: the
// object's).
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
void BuildModelPartDmaChains(PlacedObjectModel* model, ModelPart* part, ModelPartState* state, PlacedObject* unused)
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
        AllocateBackPacketBuffer(&writer, PART_CHAIN_SCRATCH_QWORDS);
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
            colorWrite.data = GS_RGBAQ_BITS(g_defaultOutlineColor.r, g_defaultOutlineColor.g, g_defaultOutlineColor.b,
                                            g_defaultOutlineColor.a, 1);
            WriteVifUnpack(&writer, VIF_UNPACK_V4_32, 1, &colorWrite, OUTLINE_VU_COLOR_ADDR);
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

// The base of the VU1 buffer the last batch went to.
s32 g_vu1BufferBase = VU1_BUFFER_FIRST_BASE;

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
#define PART_HEADER_QWORDS (sizeof(PartBatchHeader) / 16)

// The most lights collected for a part, and the most projectors for one whose strips keep no lists of their own
// (StripDrawCache::projectors).
#define PART_LIGHT_CAPACITY 128
#define PART_PROJECTOR_CAPACITY 16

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

// Sends one of a strip's packets as plain data.
static inline void SendStripPacketData(ModelStrip* strip, s32 index)
{
    VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[index], strip->packets[index]);
}

// Sends the packet of a strip that is a chain in an oscillated part, and plain data otherwise.
static inline void SendStripPacket(ModelPart* part, ModelStrip* strip, s32 index)
{
    if (part->oscillated) {
        VifPacketWriter::Call(&g_vifPacketWriter, strip->packets[index]);
    } else {
        SendStripPacketData(strip, index);
    }
}

// Sends the matrices of the bones a strip or an outline is skinned to.
template <class T>
static inline void SendBoneMatrices(PlacedObjectModel* model, T* mesh)
{
    if (mesh->boneCount > 0) {
        u32 address = mesh->unpack->boneMatrices;
        for (s32 i = 0; i < mesh->boneCount; i++) {
            VifPacketWriter::UnpackAt(&g_vifPacketWriter, &model->bones[mesh->bones[i]].skinMatrix, sizeof(Mat4),
                                      VIF_UNPACK_V4_TO_BUFFER | (BONE_MATRIX_QWORDS << VIF_UNPACK_COUNT_SHIFT), address);
            address += BONE_MATRIX_QWORDS;
        }
    }
}

// Sends a strip or an outline the model's morph weights, if it has any.
template <class T>
static inline void SendMorphWeights(PlacedObjectModel* model, T* mesh)
{
    s32 weightCount = model->morphWeightCount;
    if (weightCount > 0) {
        s32 size = weightCount * sizeof(f32);
        VifPacketWriter::UnpackAt(&g_vifPacketWriter, model->morphWeights, size,
                                  (weightCount << VIF_UNPACK_COUNT_SHIFT) | VIF_UNPACK_V1_TO_BUFFER, mesh->unpack->weights);
    }
}

// Sends a light's packet, which adds the light to the strip's batch.
static inline void SendLight(Light* light)
{
    VifPacketWriter::Refs(&g_vifPacketWriter, light->packetSize, light->packet);
}

// The EE's address of a quadword of the VU1 buffer that the batch being queued goes to.
static inline void* Vu1BufferAddress(s32 qword)
{
    return (void*)(VU1_DATA_MEMORY + (g_vu1BufferBase + qword) * 16);
}

// Has the next interrupt copy the lit colors of a strip's batch from VU1 memory to its cache (CaptureStaticLighting).
static inline void AddLightCapture(ModelStrip* strip, StripDrawCache* stripCache)
{
    LightCaptureRecord* record = g_buildLightCaptures++;
    record->begin = (Vu1LitVertex*)Vu1BufferAddress(strip->unpack->arrayOffset);
    record->end = (Vu1LitVertex*)Vu1BufferAddress(strip->unpack->arraysEnd);
    record->accumulatedLight = (Vu1Color*)Vu1BufferAddress(strip->unpack->vertexScratch);
    record->cache = stripCache;
}

// Collects the lights that reach a part (groups: LightGroupFlag bits); returns the brightest one's LightTone.
static inline s32 CollectPartLights(ModelPartRequest* self, ModelPart* part, s32 groups, s32* staticLightCount,
                                    s32* lightCount, Light** lights)
{
    return CollectLightsForSphere(g_currentWorld, &self->pos, part->radius, groups, PART_LIGHT_CAPACITY, staticLightCount,
                                  lightCount, lights);
}

// Draws a part by its prebuilt chain. There is one for each VU1 buffer the batch before can have gone in; the part's
// first batch takes the other.
static inline void SendPartChain(ModelPart* part, ModelPartState* state, PartBatchHeader* header)
{
    s32 lastInSecondBuffer = g_vu1BufferBase != VU1_BUFFER_FIRST_BASE;
    u32* tag = OpenPartBatch(1, header);
    VifPacketWriter::Pad(&g_vifPacketWriter);
    VifPacketWriter::Close(&g_vifPacketWriter, tag);
    VifPacketWriter::Call(&g_vifPacketWriter, state->chain[lastInSecondBuffer]);
    // The chain switched buffers with each batch but its first.
    if (((part->stripCount + part->outlineCount) & 1) == 0) {
        g_vu1BufferBase = VU1_BUFFER_BASE_SUM - g_vu1BufferBase;
    }
}

// The deferred draw of a model part: its header, then its strips, each with its bones, weights and
// lights and followed by the projectors that reach it, then its outlines.
void DrawModelPart(ModelPartRequest* self)
{
    PartBatchHeader header;
    Light* lights[PART_LIGHT_CAPACITY];
    TextureProjector* projectors[PART_PROJECTOR_CAPACITY];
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
            header.brightestTone = CollectPartLights(self, part, LIGHT_GROUP_STATIC, &staticLightCount, &lightCount, lights);
            header.center = self->pos;
            header.lightingMode = LIGHTING_MODE_GROUPED;
        } else if (!state) {
            header.brightestTone = CollectPartLights(self, part, LIGHT_GROUP_STATIC | LIGHT_GROUP_SKIPS_SKINNED,
                                                     &staticLightCount, &lightCount, lights);
            header.lightingMode = LIGHTING_MODE_COLLECTED;
        } else if (state->lightFrame >= g_lightingChangeFrame) {
            if (g_hasDynamicLights) {
                header.brightestTone = CollectPartLights(self, part, LIGHT_GROUP_SKIPS_SKINNED, NULL, &lightCount, lights);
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
            header.brightestTone = CollectPartLights(self, part,
                                                     LIGHT_GROUP_STATIC | LIGHT_GROUP_SKIPS_SKINNED | LIGHT_GROUP_FROZEN,
                                                     &staticLightCount, &lightCount, lights);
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
        CollectTextureProjectorsInReach(g_currentWorld, &self->pos, PART_PROJECTOR_CAPACITY, &projectorCount, projectors,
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
        SendPartChain(part, state, &header);
        return;
    }
drawStrips:
    for (i = 0; i < part->stripCount; i++) {
        ModelStrip* strip = &part->strips[i];
        StripDrawCache* stripCache = state ? &state->strips[i] : NULL;
        u32* tag = OpenPartBatch(++batchCount, &header);
        SendBoneMatrices(model, strip);
        SendMorphWeights(model, strip);
        VifPacketWriter::Pad(&g_vifPacketWriter);
        VifPacketWriter::Close(&g_vifPacketWriter, tag);

        switch (strip->material->kind) {
        case MATERIAL_KIND_LIT: {
            SendStripPacketData(strip, STRIP_PACKET_POSITIONS);
            s32 k;
            switch (header.lightingMode) {
            case LIGHTING_MODE_CACHED:
                SendStripPacket(part, strip, STRIP_PACKET_TEXTURES);
                VifPacketWriter::Refs(&g_vifPacketWriter, stripCache->baseColorQwc, stripCache->baseColorPacket);
                VifPacketWriter::Refs(&g_vifPacketWriter, stripCache->lightColorQwc, stripCache->lightColorPacket);
                break;
            case LIGHTING_MODE_CACHED_AND_DYNAMIC:
                VifPacketWriter::Refs(&g_vifPacketWriter, stripCache->lightColorQwc, stripCache->lightColorPacket);
                SendStripPacketData(strip, STRIP_PACKET_NORMALS);
                for (k = 0; k < lightCount; k++) {
                    SendLight(lights[k]);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_finishLightingProgram, VIF_CODE_FLUSHE);
                SendStripPacket(part, strip, STRIP_PACKET_TEXTURES);
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_litBatchFinishProgram, VIF_CODE_FLUSHE);
                break;
            case LIGHTING_MODE_COLLECTED:
            case LIGHTING_MODE_GROUPED:
                SendStripPacketData(strip, STRIP_PACKET_NORMALS);
                for (k = 0; k < lightCount; k++) {
                    SendLight(lights[k]);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_finishLightingProgram, VIF_CODE_FLUSHE);
                SendStripPacket(part, strip, STRIP_PACKET_TEXTURES);
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCALF, g_litBatchFinishProgram, 0);
                break;
            // The static lights alone first: once they are done an interrupt has CaptureStaticLighting copy the lit
            // colors from VU1 memory to the strip's cache. Then all the lights, if there are dynamic ones.
            case LIGHTING_MODE_RECOLLECTED:
                SendStripPacketData(strip, STRIP_PACKET_NORMALS);
                for (k = 0; k < staticLightCount; k++) {
                    SendLight(lights[k]);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_finishLightingProgram,
                                                   VIF_CODE_FLUSHE | VIF_CODE_INTERRUPT);
                AddLightCapture(strip, stripCache);
                if (k < lightCount) {
                    SendStripPacketData(strip, STRIP_PACKET_NORMALS);
                    for (k = 0; k < lightCount; k++) {
                        SendLight(lights[k]);
                    }
                    VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_finishLightingProgram, 0);
                }
                SendStripPacket(part, strip, STRIP_PACKET_TEXTURES);
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCALF, g_litBatchFinishProgram, 0);
                break;
            }
            break;
        }
        case MATERIAL_KIND_UNLIT:
        case MATERIAL_KIND_SKY:
        case MATERIAL_KIND_OVERLAY:
        case MATERIAL_KIND_WARP_PAGE:
        case MATERIAL_KIND_DEST_ALPHA_MASK:
        case MATERIAL_KIND_DEST_ALPHA_BLEND:
            SendStripPacket(part, strip, STRIP_PACKET_POSITIONS);
            break;
        // No projector shows on these two.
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
            color.data = GS_RGBAQ_BITS(model->outlineColor[0], model->outlineColor[1], model->outlineColor[2], alpha, 1);
        } else {
            u8 alpha = LimitOutlineAlpha((s32)(g_defaultOutlineColor.a * self->transform.innerFade));
            color.address = GS_RGBAQ;
            color.data = GS_RGBAQ_BITS(g_defaultOutlineColor.r, g_defaultOutlineColor.g, g_defaultOutlineColor.b, alpha, 1);
        }
        u32* tag = OpenPartBatch(++batchCount, &header);
        SendBoneMatrices(model, outline);
        SendMorphWeights(model, outline);
        VifPacketWriter::UnpackV4(&g_vifPacketWriter, &color, 1, OUTLINE_VU_COLOR_ADDR);
        VifPacketWriter::Pad(&g_vifPacketWriter);
        VifPacketWriter::Close(&g_vifPacketWriter, tag);
        VifPacketWriter::Refs(&g_vifPacketWriter, outline->qwc, outline->packet);
    }
}
