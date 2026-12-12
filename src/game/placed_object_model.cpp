// SPDX-License-Identifier: CC0-1.0
// The placed objects' models: ReadPlacedObjectModel reads a model from the level stream, the
// strip-mesh and outline packet builders lay out its VU1 batches, the attachments are
// started, bound, copied and updated with their prebuilt DMA chains, and DrawModelPart sends a
// part's batches each frame. The file ends with the static initializer that builds the outlines'
// default color g_defaultOutlineColor.
#include "common.h"
#include "cursor_animator.h"
#include "render_frame.h"
#include "game_clock.h"
#include "asm_functions.h"
#include "cone_volume.h"
#include "attachment.h"
#include "id_lookup_object.h"
#include "placed_object.h"
#include "model_build.h"
#include "world.h"
#include "animation.h"
#include "sound_record.h"
#include "asm_func.h"
#include "vu0.h"
#include "collider.h"
#include "list_iter.h"
#include "packet_writer.h"
#include "game_progress.h"
#include "screen_fade.h"
#include "screen_element.h"
#include "level_info.h"
#include "identity_key.h"
#include "strip_mesh.h"
#include "vertex_batch.h"
#include "shapes.h"
#include "word_copy.h"
#include "camera.h"
#include "object_finder.h"
#include "globals.h"
#include "functions/camera.h"
#include "functions/game_progress.h"
#include "functions/link_constraint.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/packet_writer.h"
#include "functions/range_record.h"
#include "functions/texture_upload.h"
#include "functions/vif_writer.h"
#include "functions/heap.h"
#include "functions/anim_record.h"
#include "placed_model_parts.h"
#include "math_constants.h"
#include "gs_registers.h"

// A packet buffer this reader fills (0x24 bytes: the three are 0x24 apart).
struct ModelPacket {
    u8* end;
    u8* begin;
    s32* openHeader;
    u8* cur;
    u8 pad10[0x24 - 0x10];
};

// A placed object's model, read from the level stream (ReadPlacedObjectModel); its parts, their strips,
// outlines and link records are model_part.h's.
struct ModelRecord;

// An animator's slot 6 (CursorAnimatorMethods::getOutputs) as the model reader calls it: with the
// model, the part and the strip after the outputs.
typedef void (*AnimatorBindFn)(CursorAnimator* self, s32** outs, ModelRecord* model, ModelPart* part, ModelStrip* strip);

// A strip's packets (BuildPartVifPackets fills the first six words).
struct StripPackets {
    void* firstQwc;
    void* firstBuffer;
    void* firstUnpackCursor;
    void* secondQwc;
    void* secondBuffer;
    void* secondUnpackCursor;
    u8 pad18[0x18];
};

// A part's 0x28-byte state record, the one PlacedObject::partStates points at (ModelPartState,
// model_part.h; PartLightCache below is DrawModelPart's view of it).
struct ModelPose {
    u32 areaMask;           // 0x00: the camera area bits the part is drawn under (ModelPartState::mask:
                            // QueueModelPartDraws, and QueuePlacedObjectModelParts in area cull mode 1,
                            // skip the part unless it has all of the camera's)
    StripPackets* packets;  // 0x04
    u8 pad08[8];
    f32 fade;               // 0x10: the part's own fade, 1 when read in (ModelPartState::fade: the same
                            // two ease it and scale the part's outer fade by it)
    u8 pad14[0x14];
};

struct ModelRecord {
    s32 nids;               // 0x00
    void* links;            // 0x04
    s32* ids;               // 0x08
    s32 count;              // 0x0C
    ModelPart* parts;       // 0x10
    ModelPose* poses;       // 0x14
    u8 pad18[0x28];
    s32 nweights;           // 0x40
    void* weights;          // 0x44
    void* weightsCopy;      // 0x48
    ModelLink* head;        // 0x4C
    s32 nanimators;         // 0x50
};

// A packet buffer of the model reader, set up where it is declared.
struct StripPacket : ModelPacket {
    StripPacket() { InitPacketWriter((PacketWriter*)this); }
};

struct StripOutputs {
    s32* p[3];
    StripOutputs() { FillMemory(this, 0, sizeof(*this)); }
};

// A pointer into a packet buffer moved with its copy.
// Its arguments are in RemapMeshQueueValues's order (size, start, to).
struct MovedPointer {
    static void Fix(s32* p, u32 size, u8* start, u8* to)
    {
        if (p) {
            u8*& v = *(u8**)p;
            if (v >= start && v < start + size)
                v += to - start;
        }
    }
};

// The VU1 microprograms the packet builders name, the mesh queue's count and the light count.
extern u8 g_flushBatchProgram[];
extern u8 g_stripMeshMode1Program[];
extern u8 g_outlineMode0Program[];
extern u8 g_outlineMode1Program[];
extern u8 g_outlineMorphProgram[];
extern u8 g_outlineEdgeProgram[];
extern u8 g_outlineEndProgram[];
extern u8 g_unlitBatchProgram[];
extern u8 g_unlitBatchFinishProgram[];
extern u8 g_unlitKind4BatchProgram[];
extern u8 g_unlitKind4BatchFinishProgram[];
extern u8 g_unlitExtraStreamSecondProgram[];
extern u8 g_litBatchProgram[];
extern u8 g_litBatchSecondProgram[];
extern u8 g_litBatchThirdProgram[];
extern u8 g_litBatchFinishProgram[];
extern u8 g_litBatchSecondFinishProgram[];
extern u8 g_litSkinWeightProgram[];
extern u8 g_litExtraStreamSecondProgram[];
extern u8 g_nodeLinkProgram[];
extern u8 g_skinWeightProgram[];
extern u8 g_positionDeltaProgram[];
extern u8 g_normalDeltaProgram[];
extern u8 g_normalDeltaFinishProgram[];
extern u8 g_extraStreamFirstProgram[];
extern s32 g_meshQueueCount;
extern s32 g_lightCount;

Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);

// This file's functions, named before their definitions.
void BuildAttachmentDmaChain(void* self, void* entry, void* sub, void* ctx);
void CopyAttachmentPart(AttachmentCopy* owner, void* partp, void* recp);
void BuildOutlinePacket(MeshBuildState* self, s32 mode, ModelOutline* hdr, s32 vertexCount, Vec3* vecs, s32 extra,
                   void* extraData, WeightIndices* ents, Vec3* verts, void* data, PacketWriter* pkt);
void BuildStripMeshPacket(MeshBuildState* self, ModelPart* part, s32 mode, ModelStrip* hdr, StripMesh* mesh,
                   Vec3* vecs, Vec3* nrms, u8 (*tints)[4], MeshUv* uvs, s32 vertexCount, VertexRefs* recs,
                   WeightIndices* ents, Vec3* verts, Vec3* vnrms, f32* weights, PacketWriter* pkt,
                   s32** outs);
void BuildLitStripMeshPacket(MeshBuildState* self, ModelPart* part, s32 headerByte, s32 mode, ModelStrip* hdr,
                   StripMesh* mesh, Vec3* vecs, Vec3* nrms, u8 (*tints)[4], MeshUv* uvs,
                   s32 vertexCount, VertexRefs* recs, WeightIndices* ents, Vec3* verts, Vec3* vnrms,
                   f32* weights, PacketSlot* pkt, s32** outs);
void BuildPartVifPackets(ModelPart* part, ModelStrip* strip, PartPackets* packets);

// The lights a batch is lit by (main_loop.cpp): the world, the sphere's center and radius, a mask
// of the kinds to skip, a maximum, then the static count, the total count and the lights.
s32 CollectLightsForSphere(World* world, const Vec4* center, f32 radius, u32 skipMask, s32 maxLights, s32* flagged, s32* outCount,
                  LightObject** out);

s32 ReadBufferedU8(BufferedStream* self);
// The stream readers; this file takes the unsigned 16-bit values as plain ints.
s32 ReadBufferedU16(BufferedStream* self);
s32 ReadBufferedS16(BufferedStream* self);
s32 ReadBufferedS8(BufferedStream* self);
u32 ReadBufferedU32(BufferedStream* self);
f32 ReadBufferedFloat(BufferedStream* r);
void ReadBufferedStreamBytes(BufferedStream* self, s32 remaining, void* out);
void ReadBufferedMatrix4(BufferedStream* self, void* out);
void ReadBufferedVector3(BufferedStream* src, void* dst);
void ReadBufferedVector4(BufferedStream* self, void* out);
void AlignBufferedStreamPosition(BufferedStream* self, s32 n);

// The file's .data, from 0x2623E0. g_defaultOutlineColor (a near-black) is built at startup, by
// ConstructDefaultOutlineColor and ConstructDefaultOutlineColorAtStartup. The weight tables are
// indexed by a mesh's bone count (1 to 4): the VIF UNPACK format of each vertex's weights (S-32 to
// V4-32) and the STMASK that fills the fields past the count from the row register (zeros).
ColorWord g_defaultOutlineColor(0x80101010);
s32 D_002623E4 = 1;
s32 g_outlineStmasks[6] = { 0, 1414812756, 1347440720, 1077952576, 0, 0 };
s32 g_outlineWeightFormats[6] = { -1, 0, 4, 8, 12, 0 };
s32 g_stripStmasks[6] = { 0, 1414812756, 1347440720, 1077952576, 0, 0 };
s32 g_stripWeightFormats[6] = { -1, 0, 4, 8, 12, 0 };
s32 g_litStripStmasks[6] = { 0, 1414812756, 1347440720, 1077952576, 0, 0 };
s32 g_litStripWeightFormats[5] = { -1, 0, 4, 8, 12 };
s32 g_vu1BufferBase = 0x28;

// ReadPlacedObjectModel's per-part flag word: which optional fields follow.
enum ModelPartReadFlag {
    MODEL_PART_COPIES_PART = 0x001,       // copy another part and pose by index, then read a matrix
    MODEL_PART_HAS_AREA_MASK = 0x002,     // the part is drawn only in some camera areas (ModelPose::areaMask)
    MODEL_PART_HAS_SORT_DIST = 0x004,
    MODEL_PART_HAS_FOG_STRENGTH = 0x008,
    MODEL_PART_HAS_OUTER_FADE = 0x010,
    MODEL_PART_HAS_INNER_FADE = 0x020,
    MODEL_PART_HAS_ANIMATOR = 0x040,
    MODEL_PART_HAS_ANGLE_FADE = 0x080,    // a fade by the camera's angle (ModelPartFade)
    MODEL_PART_HAS_LINK = 0x100,          // a ModelLink record
    MODEL_PART_HAS_RADIUS_SCALE = 0x200,
};

// The part defaults; FLT_MAX in the stream means "use the default".
#define MODEL_PART_DEFAULT_OUTER_FADE 1.0e10f
#define MODEL_PART_DEFAULT_INNER_FADE 2000.0f

// Reads a placed object's model from the stream and builds its draw packets; everything is
// allocated in front memory, the per-strip scratch in back memory (marked and popped per strip).
//  1. Header: two bytes (the first becomes each new part's default `skinned`, the second is passed
//     to the lit strip builder), the id count, a link table (0x90 bytes per id) and the ids
//     (s16 each), then the weight table (count byte, raw words, and a front-memory copy).
//  2. Parts (a u16 count; 0x70-byte parts and 0x28-byte poses, in parallel). Each starts with a
//     flag word: bit 0 copies another part and pose by index and reads a new matrix, otherwise the
//     defaults are set (outer fade 1e10, inner fade 2000, dist = float max); the optional fields
//     follow in order, 0x02 the area mask (ModelPose::areaMask), 0x200 radiusScale, 0x04 dist
//     (stored squared with its sign kept, float max kept as is), 0x08 fogStrength, 0x10 the outer
//     and 0x20 the inner fade distance (float max means the default; the inner is then clamped to
//     the outer), 0x40 an animator (counted in nanimators), 0x80 a fade by the camera's angle, 0x100
//     a link record (owner, id, oscillator weight mode and, unless that is -1, the four floats of
//     the weight ramp and a matrix; then three counts), pushed on the model's link list. Then the
//     part's position, radius, an ignored s16, cameraFacing, kind and flags (bytes), and the
//     camera's fog terms for the part.
//  3. A copied part calls CopyAttachmentPart and is done. Otherwise it reads its strips: for each
//     (0x50 bytes) the vectors, normals, tints, UVs and vertex refs, the mesh record (from
//     g_animRecords), up to four bones and their per-vertex weights and, when the model has
//     weights, per-vertex weight indices; it then binds the part's animator, builds the strip's
//     packets in three temporary buffers (BuildLitStripMeshPacket for mesh kind 0,
//     BuildStripMeshPacket for the other kinds), detaches each into front memory and fixes every
//     pointer into the moved packets (the mesh queue, the animator outputs and the strip's extra
//     tables), and builds the VIF packets of the strip.
//  4. Then the part's outlines (32 bytes each; DISC.md's line meshes): vertices, edge records,
//     bones, weights and morph weight indices, built by BuildOutlinePacket the same way.
//  5. At the end CollectNonNullRefs gathers the parts' animators.
void ReadPlacedObjectModel(ModelRecord* self, void* streamArg, PlacedObject* owner)
{
    BufferedStream* stream = (BufferedStream*)streamArg;

    self->nanimators = 0;
    s32 defaultSkinned = ReadBufferedU8(stream);
    s32 headerByte = ReadBufferedU8(stream);
    self->nids = ReadBufferedU8(stream);
    self->links = AllocateZeroedFrontMemory(self->nids * sizeof(ModelLink));
    self->ids = (s32*)AllocateZeroedFrontMemory(self->nids * 4);
    for (s32 n = 0; n < self->nids; n++) {
        self->ids[n] = ReadBufferedS16(stream);
    }
    self->nweights = ReadBufferedU8(stream);
    self->weights = AllocateZeroedFrontMemory(self->nweights * 4);
    ReadBufferedStreamBytes(stream, self->nweights * 4, self->weights);
    self->weightsCopy = CopyToFrontMemory(self->nweights * 4, self->weights);
    self->count = ReadBufferedU16(stream);
    self->parts = (ModelPart*)AllocateZeroedFrontMemory(self->count * sizeof(ModelPart));
    self->poses = (ModelPose*)AllocateZeroedFrontMemory(self->count * sizeof(ModelPose));
    for (s32 i = 0; i < self->count; i++) {
        ModelPart* part = &self->parts[i];
        ModelPose* pose = &self->poses[i];
        s32 j;
        s32 packetIndex;
        s32 flags = ReadBufferedU16(stream);
        if (flags & MODEL_PART_COPIES_PART) {
            s32 sourceIndex = ReadBufferedS16(stream);
            *part = self->parts[sourceIndex];
            *pose = self->poses[sourceIndex];
            part->matrix = (Mat4A*)AllocateFrontMemory(sizeof(Mat4));
            ReadBufferedMatrix4(stream, part->matrix);
        } else {
            part->outerFadeDistance = MODEL_PART_DEFAULT_OUTER_FADE;
            part->innerFadeDistance = MODEL_PART_DEFAULT_INNER_FADE;
            part->dist = F32_MAX;
            part->fogStrength = 1.0f;
            part->radiusScale = 1.0f;
            part->skinned = defaultSkinned;
            pose->fade = 1.0f;
        }
        if (flags & MODEL_PART_HAS_AREA_MASK) {
            pose->areaMask = ReadBufferedU32(stream);
        }
        if (flags & MODEL_PART_HAS_RADIUS_SCALE) {
            part->radiusScale = ReadBufferedFloat(stream);
        }
        if (flags & MODEL_PART_HAS_SORT_DIST) {
            f32 dist = ReadBufferedFloat(stream);
            if (dist == F32_MAX) {
                part->dist = F32_MAX;
            } else {
                part->dist = dist * __builtin_fabsf(dist);
            }
        }
        if (flags & MODEL_PART_HAS_FOG_STRENGTH) {
            part->fogStrength = ReadBufferedFloat(stream);
        }
        if (flags & MODEL_PART_HAS_OUTER_FADE) {
            part->outerFadeDistance = ReadBufferedFloat(stream);
            if (part->outerFadeDistance == F32_MAX) {
                part->outerFadeDistance = MODEL_PART_DEFAULT_OUTER_FADE;
            }
        }
        if (flags & MODEL_PART_HAS_INNER_FADE) {
            part->innerFadeDistance = ReadBufferedFloat(stream);
            if (part->innerFadeDistance == F32_MAX) {
                part->innerFadeDistance = MODEL_PART_DEFAULT_INNER_FADE;
            }
        }
        part->innerFadeDistance = part->outerFadeDistance <? part->innerFadeDistance;
        if (flags & MODEL_PART_HAS_ANIMATOR) {
            part->animator = ReadAnimator(streamArg);
            self->nanimators++;
        }
        if (flags & MODEL_PART_HAS_ANGLE_FADE) {
            part->fade = (ModelPartFade*)AllocateFrontMemory(sizeof(ModelPartFade));
            ReadBufferedVector3(stream, &part->fade->axis);
            ReadBufferedVector4(stream, &part->fade->cubic);
        } else {
            part->fade = 0;
        }
        if (flags & MODEL_PART_HAS_LINK) {
            ModelLink* link = (ModelLink*)AllocateZeroedFrontMemory(sizeof(ModelLink));
            link->owner = owner;
            link->part = part;
            link->id = ReadBufferedS16(stream);
            link->weightMode = ReadBufferedS8(stream);
            if (link->weightMode != -1) {
                link->endDistance = ReadBufferedFloat(stream);
                link->endWeight = ReadBufferedFloat(stream);
                link->startDistance = ReadBufferedFloat(stream);
                link->startWeight = ReadBufferedFloat(stream);
                ReadBufferedMatrix4(stream, link->matrix);
            }
            link->extraCount = ReadBufferedU8(stream);
            link->secondStream = ReadBufferedU8(stream);
            link->firstStream = ReadBufferedU8(stream);
            part->link = link;
            link->next = self->head;
            self->head = link;
        } else {
            part->link = 0;
        }
        ReadBufferedVector3(stream, part);
        part->radius = ReadBufferedFloat(stream);
        ReadBufferedS16(stream);
        part->cameraFacing = ReadBufferedU8(stream);
        part->kind = ReadBufferedU8(stream);
        part->flags = ReadBufferedU8(stream);
        ComputeCameraFogTerms(g_camera, part->fogTerms, part->fogStrength);
        if (flags & MODEL_PART_COPIES_PART) {
            CopyAttachmentPart((AttachmentCopy*)self, part, pose);
        } else {
            packetIndex = 0;
            part->nstrips = ReadBufferedU16(stream);
            part->strips = (ModelStrip*)AllocateZeroedFrontMemory(part->nstrips * sizeof(ModelStrip));
            pose->packets = (StripPackets*)AllocateZeroedFrontMemory(part->nstrips * sizeof(StripPackets));
            for (j = 0; j < part->nstrips; j++) {
                ModelStrip* strip = &part->strips[j];
                StripPackets* stripPackets = &pose->packets[j];
                s32 nvecs;
                s32 nnrms;
                s32 ntints;
                s32 nuvs;
                Vec3* vecs;
                Vec3* nrms;
                u8 (*tints)[4];
                MeshUv* uvs;
                s32 nrefs;
                VertexRefs* refs;
                WeightIndices* ents;
                Vec3* verts;
                Vec3* vnrms;
                StripMesh* mesh;
                f32* weights;
                PushBackMemoryMark();
                ReadBufferedVector3(stream, strip);
                strip->radius = ReadBufferedFloat(stream);
                nvecs = ReadBufferedU8(stream);
                nnrms = ReadBufferedU8(stream);
                ntints = ReadBufferedU8(stream);
                nuvs = ReadBufferedU8(stream);
                nrefs = ReadBufferedU8(stream);
                AlignBufferedStreamPosition(stream, 4);
                vecs = (Vec3*)AllocateBackMemory(nvecs * 12);
                ReadBufferedStreamBytes(stream, nvecs * 12, vecs);
                nrms = (Vec3*)AllocateBackMemory(nnrms * 12);
                ReadBufferedStreamBytes(stream, nnrms * 12, nrms);
                tints = (u8 (*)[4])AllocateBackMemory(ntints * 4);
                ReadBufferedStreamBytes(stream, ntints * 4, tints);
                uvs = (MeshUv*)AllocateBackMemory(nuvs * 8);
                ReadBufferedStreamBytes(stream, nuvs * 8, uvs);
                refs = (VertexRefs*)AllocateBackMemory(nrefs * 4);
                ReadBufferedStreamBytes(stream, nrefs * 4, refs);
                mesh = (StripMesh*)&g_animRecords[ReadBufferedU16(stream)];
                strip->mesh = mesh;
                strip->litScale = ReadBufferedU8(stream);
                strip->nbones = ReadBufferedU8(stream);
                for (s32 n = 0; n < strip->nbones; n++) {
                    strip->bones[n] = ReadBufferedU8(stream);
                }
                s32 size = strip->nbones * nvecs * 4;
                weights = (f32*)AllocateBackMemory(size);
                ReadBufferedStreamBytes(stream, size, weights);
                if (self->nweights != 0) {
                    s32 weight;
                    s32 nverts = ReadBufferedU16(stream);
                    verts = (Vec3*)AllocateBackMemory(nverts * 12);
                    ReadBufferedStreamBytes(stream, nverts * 12, verts);
                    s32 nvnrms = ReadBufferedU16(stream);
                    vnrms = (Vec3*)AllocateBackMemory(nvnrms * 12);
                    ReadBufferedStreamBytes(stream, nvnrms * 12, vnrms);
                    ents = (WeightIndices*)AllocateBackMemory(self->nweights * 8);
                    for (weight = 0; weight < self->nweights; weight++) {
                        ents[weight].pos = (u16*)AllocateBackMemory(nrefs * 2);
                        ReadBufferedStreamBytes(stream, nrefs * 2, ents[weight].pos);
                        ents[weight].nrm = (u16*)AllocateBackMemory(nrefs * 2);
                        ReadBufferedStreamBytes(stream, nrefs * 2, ents[weight].nrm);
                    }
                }
                StripPacket packets[3];
                s32 queued = g_meshQueueCount;
                for (s32 n = 0; n < 3; n++) {
                    AllocateTempPacketBuffer((PacketWriter*)&packets[n], 0x400);
                }
                StripOutputs outs;
                CursorAnimator* anim = part->animator;
                if (anim != 0 && anim->methods->getOutputs != 0) {
                    ((AnimatorBindFn)anim->methods->getOutputs)(anim, outs.p, self, part, strip);
                }
                switch (mesh->kind) {
                case 1:
                case 4:
                case 5:
                case 6:
                case 7:
                case 8:
                case 9:
                case 10:
                    BuildStripMeshPacket((MeshBuildState*)self, part, packetIndex++, strip, mesh,
                                         vecs, nrms, tints, uvs, nrefs, refs, ents, verts, vnrms, weights,
                                         (PacketWriter*)packets, outs.p);
                    break;
                case 0:
                    BuildLitStripMeshPacket((MeshBuildState*)self, part, headerByte, packetIndex++, strip,
                                            mesh, vecs, nrms, tints, uvs, nrefs, refs, ents, verts, vnrms, weights,
                                            (PacketSlot*)packets, outs.p);
                    break;
                }
                u8* starts[3];
                for (s32 n = 0; n < 3; n++) {
                    if (packets[n].cur != packets[n].begin) {
                        DetachPacketBufferCopy((PacketWriter*)&packets[n], &strip->qwc[n], &starts[n], (void**)&strip->addr[n], 0x13);
                        RemapMeshQueueValues(queued, strip->qwc[n] * 16, starts[n], strip->addr[n]);
                        MovedPointer::Fix(outs.p[1], strip->qwc[n] * 16, starts[n], strip->addr[n]);
                        MovedPointer::Fix(outs.p[2], strip->qwc[n] * 16, starts[n], strip->addr[n]);
                        if (strip->extra != 0) {
                            StripExtra* extra = strip->extra;
                            MovedPointer::Fix(&extra->positions, strip->qwc[n] * 16, starts[n], strip->addr[n]);
                            for (s32 slot = 0; slot < part->link->extraCount; slot++) {
                                MovedPointer::Fix(&extra->secondStreamTags[slot], strip->qwc[n] * 16, starts[n], strip->addr[n]);
                                MovedPointer::Fix(&extra->firstStreamTags[slot], strip->qwc[n] * 16, starts[n], strip->addr[n]);
                                MovedPointer::Fix(&extra->streamData[slot], strip->qwc[n] * 16, starts[n], strip->addr[n]);
                            }
                        }
                    }
                }
                // The strip's unpack pointer moves with its first packet.
                strip->unpack = (StripUnpack*)((u8*)strip->unpack + (s32)(strip->addr[0] - starts[0]));
                BuildPartVifPackets(part, strip, (PartPackets*)stripPackets);
                PopBackMemoryMark();
            }
            part->noutlines = ReadBufferedU16(stream);
            part->outlines = (ModelOutline*)AllocateZeroedFrontMemory(part->noutlines * sizeof(ModelOutline));
            for (s32 outlineIndex = 0; outlineIndex < part->noutlines; outlineIndex++) {
                ModelOutline* outline = &part->outlines[outlineIndex];
                s32 n;
                s32 nvecs;
                Vec3* vecs;
                s32 nextra;
                void* extra;
                f32* weights;
                WeightIndices* ents;
                Vec3* verts;
                PushBackMemoryMark();
                nvecs = ReadBufferedU8(stream);
                vecs = (Vec3*)AllocateBackMemory(nvecs * 12);
                ReadBufferedStreamBytes(stream, nvecs * 12, vecs);
                nextra = ReadBufferedU8(stream);
                extra = AllocateBackMemory(nextra * 4);
                ReadBufferedStreamBytes(stream, nextra * 4, extra);
                outline->nbones = ReadBufferedU8(stream);
                for (n = 0; n < outline->nbones; n++) {
                    outline->bones[n] = ReadBufferedU8(stream);
                }
                s32 size = outline->nbones * nvecs * 4;
                weights = (f32*)AllocateBackMemory(size);
                ReadBufferedStreamBytes(stream, size, weights);
                if (self->nweights != 0) {
                    s32 weight;
                    s32 nverts = ReadBufferedU16(stream);
                    verts = (Vec3*)AllocateBackMemory(nverts * 12);
                    ReadBufferedStreamBytes(stream, nverts * 12, verts);
                    ents = (WeightIndices*)AllocateBackMemory(self->nweights * 8);
                    for (weight = 0; weight < self->nweights; weight++) {
                        ents[weight].pos = (u16*)AllocateBackMemory(nvecs * 2);
                        ReadBufferedStreamBytes(stream, nvecs * 2, ents[weight].pos);
                        ents[weight].nrm = 0;
                    }
                }
                ModelPacket packet;
                InitPacketWriter((PacketWriter*)&packet);
                s32 queued = g_meshQueueCount;
                AllocateTempPacketBuffer((PacketWriter*)&packet, self->nweights * 128 + 0x400);
                BuildOutlinePacket((MeshBuildState*)self, packetIndex++, outline, nvecs, vecs, nextra, extra, ents, verts, weights, (PacketWriter*)&packet);
                u8* start;
                DetachPacketBufferCopy((PacketWriter*)&packet, &outline->qwc, &start, (void**)&outline->addr, 0x13);
                RemapMeshQueueValues(queued, outline->qwc * 16, start, outline->addr);
                // The unpack pointer moves with the packet.
                outline->unpack = (u16*)((u8*)outline->unpack + (s32)(outline->addr - start));
                PopBackMemoryMark();
            }
        }
    }
    CollectNonNullRefs((RefOwner*)self);
}

// Writes the VIF MSCAL that starts a strip-mesh microprogram for a drawn part: mode 0 starts one
// program, mode 1 another; any other mode writes nothing.
void WriteStripMeshMscal(s32 mode, void* writer)
{
    switch (mode) {
    case 0:
        WriteVifMscal((PacketWriter*)writer, g_flushBatchProgram);
        break;
    case 1:
        WriteVifMscal((PacketWriter*)writer, g_stripMeshMode1Program);
        break;
    }
}

// Writes the VIF MSCAL that starts an outline's prologue for a drawn part: mode 0 combines the
// part's transform with the camera, mode 1 takes both from the other VU1 buffer; any other mode
// writes nothing.
void WriteOutlineMscal(s32 mode, void* writer)
{
    switch (mode) {
    case 0:
        WriteVifMscal((PacketWriter*)writer, g_outlineMode0Program);
        break;
    case 1:
        WriteVifMscal((PacketWriter*)writer, g_outlineMode1Program);
        break;
    }
}

// The GS's RGBAQ register value of a color, with Q 1.0.
static inline u64 PackRgbaq(u8 a, u8 r, u8 g, u8 b)
{
    return (u64)r | ((u64)g << 8) | ((u64)b << 16) | ((u64)a << 24) | (1ULL << 32);
}

// Builds the packet of one of a part's outlines, the ink lines drawn along the model's silhouette
// (alternate.vsm, g_outlineEdgeProgram): at TOP+0x18 a state packet, its GIF tag and ALPHA_1's
// normal blending (its RGBAQ quadword at 0x1A is not copied: DrawModelPart and
// BuildAttachmentDmaChain upload the outline color there), then at 0x1B and 0x23 two copies of a
// pair of GIF tags, each tag a line of two vertices: first an antialiased, blended line tested
// against depth (GREATER), then the same line writing depth only. After them the outline's
// vertices (from 0x2B), its bones' weights, the deltas of each morph weight
// (g_outlineMorphProgram) and the edge records, four vertex indices each (V4-8: the edge b-c and
// the far corners a and d of its two faces); then the prologue, the edge program and the end.
void BuildOutlinePacket(MeshBuildState* self, s32 mode, ModelOutline* hdr, s32 vertexCount, Vec3* vecs, s32 extra,
                   void* extraData, WeightIndices* ents, Vec3* verts, void* data, PacketWriter* pkt)
{
    PacketWriter gif;
    u32 buf[4];
    s32 i;
    Vec3* out;
    s32 off = 0x2B;

    ReserveVifUnpack(pkt, 0xD, 2, 0x16, 0, (u8**)&hdr->unpack);
    FillMemory(hdr->unpack, 0, 0x10);
    InitGifPacket(&gif);
    AllocateTempPacketBuffer(&gif, 8);
    // The state packet: normal blending, then the color, whose quadword the copy leaves out.
    BeginGifTag(&gif, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(&gif, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRegisterWrite(&gif, GS_RGBAQ, PackRgbaq(g_defaultOutlineColor.a, g_defaultOutlineColor.r, g_defaultOutlineColor.g, g_defaultOutlineColor.b));
    CloseGifTag(&gif, 1);
    CopyWordsToWriter(pkt, 0xC, 2, (u32*)gif.begin, 0x18);
    RewindPacketBuffer(&gif);
    // An edge's two lines: antialiased and blended, then depth only; the edge program fills in
    // their vertices.
    BeginGifTag(&gif, GS_PRIM_LINE | GS_PRIM_BLEND | GS_PRIM_ANTIALIAS, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&gif, GS_TEST_1, GS_TEST(0, GS_ATEST_NEVER, 0, GS_AFAIL_KEEP, 0, 0, 1, GS_ZTEST_GREATER));
    AddGifXyzfEntry(&gif, 0, 0, 0, 0);
    AddGifXyzfEntry(&gif, 0, 0, 0, 0);
    CloseGifTag(&gif, 0);
    BeginGifTag(&gif, GS_PRIM_LINE, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(&gif, GS_TEST_1, GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_DEPTH_ONLY, 0, 0, 1, GS_ZTEST_GREATER));
    AddGifXyzfEntry(&gif, 0, 0, 0, 0);
    AddGifXyzfEntry(&gif, 0, 0, 0, 0);
    CloseGifTag(&gif, 1);
    CopyWordsToWriter(pkt, 0xC, 2, (u32*)gif.begin, 0x1B);
    // The second tag's two quadwords from offset 0x40, after the first tag.
    CopyWordsToWriter(pkt, 0xC, 2, (u32*)(gif.begin + 0x40), 0x1F);
    CopyWordsToWriter(pkt, 0xC, 2, (u32*)gif.begin, 0x23);
    CopyWordsToWriter(pkt, 0xC, 2, (u32*)(gif.begin + 0x40), 0x27);

    hdr->unpack[0] = off;
    off += vertexCount;
    hdr->unpack[1] = off;
    CopyWordsToWriter(pkt, 8, vertexCount, (u32*)vecs, hdr->unpack[0]);
    if (hdr->nbones > 0)
    {
        hdr->unpack[4] = off;
        off += hdr->nbones * 4;
        hdr->unpack[5] = off;
        QuadClear::Clear(buf);
        off += vertexCount;
        WriteVifStrow(pkt, buf);
        WriteVifStmask(pkt, g_outlineStmasks[hdr->nbones]);
        CopyWordsToWriter(pkt, g_outlineWeightFormats[hdr->nbones], vertexCount, (u32*)data, hdr->unpack[5]);
        WriteVifStmask(pkt, 0);
    }
    s32 end = off + extra;
    if (self->nweights != 0)
    {
        hdr->unpack[5] = off;
        hdr->unpack[6] = self->nweights + off;
        for (i = 0; i < self->nweights; i++)
        {
            CopyWordsToWriter(pkt, 0, 1, (u32*)&i, 0x1D);
            ReserveVifUnpack(pkt, 8, vertexCount, hdr->unpack[6], 0, (u8**)&out);
            u16* idx = ents[i].pos;
            for (s32 k = 0; k < vertexCount; k++)
            {
                Vec3* target = &verts[idx[k]];
                out[k].x = target->x - vecs[k].x;
                out[k].y = target->y - vecs[k].y;
                out[k].z = target->z - vecs[k].z;
            }
            WriteVifMscal(pkt, g_outlineMorphProgram);
            WriteVifFlushE(pkt);
        }
    }
    hdr->unpack[2] = off;
    hdr->unpack[3] = end;
    CopyWordsToWriter(pkt, 0xE, extra, (u32*)extraData, hdr->unpack[2]);
    WriteOutlineMscal(mode, pkt);
    WriteVifMscal(pkt, g_outlineEdgeProgram);
    WriteVifMscal(pkt, g_outlineEndProgram);
}

// Builds the VIF packets of an unlit strip mesh (the lit one is BuildLitStripMeshPacket): the
// unpack header, then the vertex positions, colors and UVs, with weights and deltas when skinned,
// per the mesh's kind.
void BuildStripMeshPacket(MeshBuildState* self, ModelPart* part, s32 mode, ModelStrip* hdr, StripMesh* mesh,
                   Vec3* vecs, Vec3* nrms, u8 (*tints)[4], MeshUv* uvs, s32 vertexCount, VertexRefs* recs,
                   WeightIndices* ents, Vec3* verts, Vec3* vnrms, f32* weights, PacketWriter* pkt,
                   s32** outs)
{
    u32 buf[4];
    f32* uvOut;
    f32* posOut;
    s32 nodeLinkSize;
    u8* nodeLinkCursor;
    f32* wOut;
    s32 k;
    Vec3* dOut;
    u8* cOut;
    s32 stripSize;
    u8* stripCursor;
    s32 off;
    s32 hasUv;
    s32 tinted;
    void* tail;
    void* head;
    AnimCursor* node;
    s32 i;
    VertexRefs* ref;

    // A part with attachments gets its own DMA chain, returned from at the end.
    if (part->link != 0) {
        BeginDmaTag(pkt);
    }
    // The header the microprograms read: where each block of the batch starts in VU memory.
    ReserveVifUnpack(pkt, 0xD, 3, 0xB, 0, (u8**)&hdr->unpack);
    off = 0x24;
    FillMemory(hdr->unpack, 0, 0x18);
    hdr->unpack->vertexStride = 3;
    hdr->unpack->off[0] = off;
    off = vertexCount * 3 + 0x24;
    hdr->unpack->off[1] = off;
    // The microprograms by kind of mesh, and whether it has UVs and per-vertex tints.
    switch (mesh->kind) {
    case 1:
    case 5:
    case 6:
    case 7:
    case 8:
    case 10:
        head = g_unlitBatchFinishProgram;
        tail = g_unlitBatchProgram;
        tinted = 1;
        hasUv = 1;
        break;
    case 4:
        head = g_unlitKind4BatchFinishProgram;
        tail = g_unlitKind4BatchProgram;
        hasUv = mesh->mode & 2;
        tinted = hasUv;
        break;
    case 9:
        head = g_unlitBatchFinishProgram;
        tail = g_unlitBatchProgram;
        hasUv = 0;
        tinted = 1;
        break;
    }
    cOut = 0;
    uvOut = 0;
    // Each vertex is three quadwords (UV, color, position), written interleaved.
    WriteVifStcycl(pkt, 1, 3);
    if (hasUv) {
        ReserveVifUnpack(pkt, 8, vertexCount, hdr->unpack->off[0], 0, (u8**)&uvOut);
    }
    ReserveVifUnpack(pkt, 0xC, vertexCount, hdr->unpack->off[0] + 2, 0, (u8**)&posOut);
    WriteVifStcycl(pkt, 1, 1);
    if (outs[0] != 0) {
        *outs[0] = vertexCount;
    }
    if (outs[1] != 0) {
        *outs[1] = (s32)posOut;
    }
    if (outs[2] != 0) {
        *outs[2] = (s32)uvOut;
    }
    if (part->link != 0) {
        StripExtra* extra = (StripExtra*)AllocateZeroedFrontMemory(0x34);
        hdr->extra = extra;
        extra->positions = (s32)posOut;
    }
    // The UVs (0 for none), and the positions with the fog term in w (a vertex with flag bit 7 gets
    // a different base).
    for (i = 0; i < vertexCount; i++) {
        ref = &recs[i];
        if (hasUv) {
            if (ref->uv == 0xFF) {
                uvOut[0] = uvOut[1] = 0.0f;
            } else {
                uvOut[0] = uvs[ref->uv].u;
                uvOut[1] = uvs[ref->uv].v;
            }
            uvOut[2] = 1.0f;
            uvOut += 3;
        }
        *(Vec3*)posOut = vecs[recs[i].pos];
        if (recs[i].flags >> 7) {
            posOut[3] = part->fogTerms[0] + 32768.0f;
        } else {
            posOut[3] = part->fogTerms[0] + 28672.0f;
        }
        posOut += 4;
    }
    // The mesh's animation cursor, from the part's animator or the mesh's own hook; one that links
    // a node sends it ahead.
    node = 0;
    if (part->animator != 0) {
        node = part->animator->methods->findCursor(part->animator, (const AnimRecord*)mesh);
    }
    if (node == 0 && mesh->hook != 0) {
        node = ((CursorHook*)mesh->hook)->vt[5]((CursorHook*)mesh->hook, mesh);
    }
    WriteStripMeshMscal(mode, pkt);
    if (node != 0 && (node->flags & 2)) {
        ReserveVifUnpack(pkt, 4, 1, 0x16, &nodeLinkSize, &nodeLinkCursor);
        QueueNodeLink(nodeLinkCursor, nodeLinkSize, node);
        WriteVifMscal(pkt, g_nodeLinkProgram);
    }
    // Skinning: each vertex's bone weights.
    if (hdr->nbones > 0) {
        hdr->unpack->off[2] = off;
        off += hdr->nbones * 4;
        hdr->unpack->off[3] = off;
        off += vertexCount;
        FillMemory(buf, 0, 0x10);
        WriteVifStrow(pkt, buf);
        WriteVifStmask(pkt, g_stripStmasks[hdr->nbones]);
        ReserveVifUnpack(pkt, g_stripWeightFormats[hdr->nbones], vertexCount, hdr->unpack->off[3], 0, (u8**)&wOut);
        WriteVifStmask(pkt, 0);
        for (i = 0; i < vertexCount; i++) {
            ref = &recs[i];
            for (s32 j = 0; j < hdr->nbones; j++) {
                *wOut++ = weights[ref->pos * hdr->nbones + j];
            }
        }
        WriteVifMscal(pkt, g_skinWeightProgram);
    }
    // Morph targets: each target's position deltas from the base mesh.
    if (self->nweights != 0) {
        hdr->unpack->off[3] = off;
        off += self->nweights;
        hdr->unpack->strip[3] = off;
        for (k = 0; k < self->nweights; k++) {
            if (k > 0) {
                WriteVifFlushE(pkt);
            }
            CopyWordsToWriter(pkt, 0, 1, (u32*)&k, 0x16);
            ReserveVifUnpack(pkt, 8, vertexCount, hdr->unpack->strip[3], 0, (u8**)&dOut);
            u16* idx = ents[k].pos;
            for (i = 0; i < vertexCount; i++) {
                ref = &recs[i];
                Vec3* target = &verts[idx[i]];
                dOut[i].x = target->x - vecs[ref->pos].x;
                dOut[i].y = target->y - vecs[ref->pos].y;
                dOut[i].z = target->z - vecs[ref->pos].z;
            }
            WriteVifMscal(pkt, g_positionDeltaProgram);
        }
    }
    // The attachment streams of a linked part.
    if (hdr->extra != 0) {
        StripExtra* extra = hdr->extra;
        for (s32 i = 0; i < part->link->extraCount; i++) {
            ReserveVifUnpack(pkt, 0xC, vertexCount, off, 0, (u8**)&extra->streamData[i]);
            if (part->link->firstStream != 0) {
                WriteVifUnpack(pkt, 0xC, 4, 0, 0x16, &extra->firstStreamTags[i]);
                WriteVifMscal(pkt, g_extraStreamFirstProgram);
                WriteVifFlushE(pkt);
            }
            if (part->link->secondStream != 0) {
                WriteVifUnpack(pkt, 0xC, 4, 0, 0x16, &extra->secondStreamTags[i]);
                WriteVifMscal(pkt, g_unlitExtraStreamSecondProgram);
                WriteVifFlushE(pkt);
            }
        }
        hdr->unpack->off[3] = off;
        off += vertexCount;
    }
    WriteVifMscal(pkt, tail);
    // The colors: the mesh color halved, or blended with the vertex's tint.
    if (tinted) {
        WriteVifStcycl(pkt, 1, 3);
        ReserveVifUnpack(pkt, 0xE, vertexCount, hdr->unpack->off[0] + 1, 0, &cOut);
        WriteVifStcycl(pkt, 1, 1);
        for (i = 0; i < vertexCount; i++) {
            s32 j;
            ref = &recs[i];
            if ((ref->flags & 0x7F) == 0x7F) {
                for (j = 0; j < 4; j++) {
                    cOut[j] = (mesh->color[j] + 1) >> 1;
                }
            } else {
                for (j = 0; j < 4; j++) {
                    cOut[j] = (mesh->color[j] * tints[ref->flags & 0x7F][j] + 0x100) / 0x1FE;
                }
            }
            cOut += 4;
        }
    }
    // The strips' index lists, then start the batch.
    for (s32 i = 0; i < mesh->nstrips; i++) {
        FrameSource* source = &mesh->strips[i];
        ReserveVifUnpack(pkt, 0xC, source->stride, off, &stripSize, &stripCursor);
        QueueMeshStrip(mesh, source, stripCursor, stripSize, vertexCount, node);
        hdr->unpack->strip[i] = off;
        off += source->stride;
    }
    WriteVifMscalf(pkt, head);
    if (part->link != 0) {
        CloseDmaTag(pkt);
        AddDmaReturnTag(pkt);
    }
}

// Builds the VIF packets of a lit strip mesh: the unpack header, then the vertex positions,
// normals, colors and UVs of the strip (with the skin weights and their deltas when the mesh is
// skinned or morphs), marking the owner lit.
void BuildLitStripMeshPacket(MeshBuildState* self, ModelPart* part, s32 headerByte, s32 mode, ModelStrip* hdr,
                   StripMesh* mesh, Vec3* vecs, Vec3* nrms, u8 (*tints)[4], MeshUv* uvs,
                   s32 vertexCount, VertexRefs* recs, WeightIndices* ents, Vec3* verts, Vec3* vnrms,
                   f32* weights, PacketSlot* pkt, s32** outs)
{
    u32 buf[4];
    f32* posOut;
    f32* wOut;
    s32 k;
    Vec3* dOut;
    QuadLanes* quads;
    f32* nOut;
    u8* cOut;
    Vec3* nDelta;
    f32* uvOut;
    s32 nodeLinkSize;
    u8* nodeLinkCursor;
    s32 stripSize;
    u8* stripCursor;
    s32 off;
    AnimCursor* node;
    s32 i;
    VertexRefs* ref;

    // A part with attachments gets its own DMA chain, returned from at the end.
    if (part->link != 0) {
        BeginDmaTag((PacketWriter*)&pkt[2]);
    }
    part->lit = 1;
    // The header the microprograms read; a lit vertex is four quadwords, and a skinned part's
    // blocks are aligned to four vertices.
    ReserveVifUnpack((PacketWriter*)&pkt[0], 0xD, 3, 0xB, 0, (u8**)&hdr->unpack);
    off = 0x24;
    FillMemory(hdr->unpack, 0, 0x18);
    hdr->unpack->vertexStride = 4;
    hdr->unpack->litScale = hdr->litScale * 0x7FA6 / 0xFF;
    hdr->unpack->off[0] = off;
    off = vertexCount * 4 + 0x24;
    hdr->unpack->off[1] = off;
    if (hdr->nbones != 0 || self->nweights != 0) {
        part->skinned = 1;
    }
    if (part->skinned != 0) {
        off += (((vertexCount + 3) & ~3) - vertexCount) * 4;
    }
    hdr->unpack->strip[3] = off;
    off += vertexCount;
    // Packet 0: the positions with the fog term in w, then the bone weights and the morph targets'
    // position deltas.
    WriteVifStcycl((PacketWriter*)&pkt[0], 1, 4);
    ReserveVifUnpack((PacketWriter*)&pkt[0], 0xC, vertexCount, hdr->unpack->off[0] + 3, 0, (u8**)&posOut);
    WriteVifStcycl((PacketWriter*)&pkt[0], 1, 1);
    if (outs[0] != 0) {
        *outs[0] = vertexCount;
    }
    if (outs[1] != 0) {
        *outs[1] = (s32)posOut;
    }
    if (part->link != 0) {
        StripExtra* extra = (StripExtra*)AllocateZeroedFrontMemory(0x34);
        hdr->extra = extra;
        extra->positions = (s32)posOut;
    }
    for (i = 0; i < vertexCount; i++) {
        ref = &recs[i];
        *(Vec3*)posOut = vecs[ref->pos];
        if (ref->flags >> 7) {
            posOut[3] = part->fogTerms[0] + 32768.0f;
        } else {
            posOut[3] = part->fogTerms[0] + 28672.0f;
        }
        posOut += 4;
    }
    WriteStripMeshMscal(mode, &pkt[0]);
    if (hdr->nbones > 0) {
        hdr->unpack->off[2] = off;
        off += hdr->nbones * 4;
        hdr->unpack->off[3] = off;
        off += vertexCount;
        FillMemory(buf, 0, 0x10);
        WriteVifStrow((PacketWriter*)&pkt[0], buf);
        WriteVifStmask((PacketWriter*)&pkt[0], g_litStripStmasks[hdr->nbones]);
        ReserveVifUnpack((PacketWriter*)&pkt[0], g_litStripWeightFormats[hdr->nbones], vertexCount, hdr->unpack->off[3], 0, (u8**)&wOut);
        WriteVifStmask((PacketWriter*)&pkt[0], 0);
        for (i = 0; i < vertexCount; i++) {
            ref = &recs[i];
            for (s32 j = 0; j < hdr->nbones; j++) {
                *wOut++ = weights[ref->pos * hdr->nbones + j];
            }
        }
        WriteVifMscal((PacketWriter*)&pkt[0], g_skinWeightProgram);
    }
    if (self->nweights != 0) {
        hdr->unpack->off[3] = off;
        off += self->nweights;
        for (k = 0; k < self->nweights; k++) {
            CopyWordsToWriter((PacketWriter*)&pkt[0], 0, 1, (u32*)&k, 0x16);
            ReserveVifUnpack((PacketWriter*)&pkt[0], 8, vertexCount, hdr->unpack->strip[3], 0, (u8**)&dOut);
            u16* idx = ents[k].pos;
            for (i = 0; i < vertexCount; i++) {
                ref = &recs[i];
                Vec3* target = &verts[idx[i]];
                dOut[i].x = target->x - vecs[ref->pos].x;
                dOut[i].y = target->y - vecs[ref->pos].y;
                dOut[i].z = target->z - vecs[ref->pos].z;
            }
            WriteVifMscal((PacketWriter*)&pkt[0], g_positionDeltaProgram);
            WriteVifFlushE((PacketWriter*)&pkt[0]);
        }
    }
    // Packet 1: the normals (in groups of four vertices, one coordinate to a quadword, when skinned
    // without bones or morphs) and the colors, with the morph targets' normal deltas.
    WriteVifStcycl((PacketWriter*)&pkt[1], 1, 4);
    if (part->skinned != 0 && hdr->nbones == 0 && self->nweights == 0) {
        ReserveVifUnpack((PacketWriter*)&pkt[1], 0xC, (vertexCount + 3) & ~3, hdr->unpack->off[0], 0, (u8**)&quads);
        nOut = 0;
    } else {
        ReserveVifUnpack((PacketWriter*)&pkt[1], 0xC, vertexCount, hdr->unpack->off[0], 0, (u8**)&nOut);
        quads = 0;
    }
    ReserveVifUnpack((PacketWriter*)&pkt[1], 0xE, vertexCount, hdr->unpack->off[0] + 1, 0, &cOut);
    WriteVifStcycl((PacketWriter*)&pkt[1], 1, 1);
    if (hdr->nbones > 0) {
        WriteVifMscal((PacketWriter*)&pkt[1], g_litSkinWeightProgram);
    }
    if (self->nweights > 0) {
        for (s32 m = 0; m < self->nweights; m++) {
            if (m > 0) {
                WriteVifFlushE((PacketWriter*)&pkt[1]);
            }
            ReserveVifUnpack((PacketWriter*)&pkt[1], 8, vertexCount, hdr->unpack->strip[3], 0, (u8**)&nDelta);
            u16* idx = ents[m].nrm;
            for (i = 0; i < vertexCount; i++) {
                ref = &recs[i];
                Vec3* target = &vnrms[idx[i]];
                nDelta[i].x = target->x - nrms[ref->nrm].x;
                nDelta[i].y = target->y - nrms[ref->nrm].y;
                nDelta[i].z = target->z - nrms[ref->nrm].z;
            }
            WriteVifMscal((PacketWriter*)&pkt[1], g_normalDeltaProgram);
        }
        WriteVifMscal((PacketWriter*)&pkt[1], g_normalDeltaFinishProgram);
    }
    WriteVifMscal((PacketWriter*)&pkt[1], g_litBatchProgram);
    // The colors as in the unlit mesh; each normal carries the color's brightness in w.
    for (i = 0; i < vertexCount; i++) {
        s32 j;
        ref = &recs[i];
        if ((ref->flags & 0x7F) == 0x7F) {
            for (j = 0; j < 4; j++) {
                cOut[j] = (mesh->color[j] + 1) >> 1;
            }
        } else {
            for (j = 0; j < 4; j++) {
                cOut[j] = (mesh->color[j] * tints[ref->flags & 0x7F][j] + 0x100) / 0x1FE;
            }
        }
        if (nOut != 0) {
            if (ref->nrm == 0xFF) {
                nOut[0] = nOut[1] = nOut[2] = 0.0f;
            } else {
                *(Vec3*)nOut = nrms[ref->nrm];
            }
            nOut[3] = (cOut[0] + cOut[1] + cOut[2]) * 0.33333334f;
            nOut += 4;
        }
        cOut += 4;
    }
    if (quads != 0) {
        for (i = 0; i < vertexCount; i += 4) {
            for (s32 j = 0; j < 4; j++) {
                if (i + j < vertexCount) {
                    quads->x[j] = nrms[recs[i + j].nrm].x;
                    quads->y[j] = nrms[recs[i + j].nrm].y;
                    quads->z[j] = nrms[recs[i + j].nrm].z;
                } else {
                    quads->x[j] = quads->y[j] = quads->z[j] = 0.0f;
                }
            }
            FillMemory(quads->w, 0, 0x10);
            quads++;
        }
    }
    // Packet 2: the UVs, the animation cursor's node, the attachment streams and the strips' index
    // lists.
    WriteVifStcycl((PacketWriter*)&pkt[2], 1, 4);
    ReserveVifUnpack((PacketWriter*)&pkt[2], 8, vertexCount, hdr->unpack->off[0], 0, (u8**)&uvOut);
    WriteVifStcycl((PacketWriter*)&pkt[2], 1, 1);
    if (outs[2] != 0) {
        *outs[2] = (s32)uvOut;
    }
    for (i = 0; i < vertexCount; i++) {
        ref = &recs[i];
        if (ref->uv == 0xFF) {
            uvOut[0] = uvOut[1] = 0.0f;
        } else {
            uvOut[0] = uvs[ref->uv].u;
            uvOut[1] = uvs[ref->uv].v;
        }
        uvOut[2] = 1.0f;
        uvOut += 3;
    }
    node = 0;
    if (part->animator != 0) {
        node = part->animator->methods->findCursor(part->animator, (const AnimRecord*)mesh);
    }
    if (node == 0 && mesh->hook != 0) {
        node = mesh->hook->vt[5](mesh->hook, mesh);
    }
    if (node != 0 && (node->flags & 2)) {
        ReserveVifUnpack((PacketWriter*)&pkt[2], 4, 1, 0x16, &nodeLinkSize, &nodeLinkCursor);
        QueueNodeLink(nodeLinkCursor, nodeLinkSize, node);
        WriteVifMscal((PacketWriter*)&pkt[2], g_nodeLinkProgram);
    }
    if (hdr->extra != 0) {
        StripExtra* extra = hdr->extra;
        for (s32 i = 0; i < part->link->extraCount; i++) {
            ReserveVifUnpack((PacketWriter*)&pkt[2], 0xC, vertexCount, off, 0, (u8**)&extra->streamData[i]);
            if (part->link->firstStream != 0) {
                WriteVifUnpack((PacketWriter*)&pkt[2], 0xC, 4, 0, 0x16, &extra->firstStreamTags[i]);
                WriteVifMscal((PacketWriter*)&pkt[2], g_extraStreamFirstProgram);
                WriteVifFlushE((PacketWriter*)&pkt[2]);
            }
            if (part->link->secondStream != 0) {
                WriteVifUnpack((PacketWriter*)&pkt[2], 0xC, 4, 0, 0x16, &extra->secondStreamTags[i]);
                WriteVifMscal((PacketWriter*)&pkt[2], g_litExtraStreamSecondProgram);
                WriteVifFlushE((PacketWriter*)&pkt[2]);
            }
        }
        hdr->unpack->off[3] = off;
        off += vertexCount;
    }
    WriteVifMscal((PacketWriter*)&pkt[2], g_litBatchThirdProgram);
    s32 slot = 0;
    for (s32 i = 0; i < mesh->nstrips; i++) {
        FrameSource* source = &mesh->strips[i];
        ReserveVifUnpack((PacketWriter*)&pkt[2], 0xC, source->stride, off, &stripSize, &stripCursor);
        QueueMeshStrip(mesh, source, stripCursor, stripSize, vertexCount, node);
        hdr->unpack->strip[slot++] = off;
        off += source->stride;
    }
    if (part->link != 0) {
        CloseDmaTag((PacketWriter*)&pkt[2]);
        AddDmaReturnTag((PacketWriter*)&pkt[2]);
    }
}

// The unpack codes the part drawer writes (into the current VU1 buffer) and where its packets go
// in VU1 memory.
#define VIF_UNPACK_V4_TO_BUFFER (VIF_CODE_UNPACK | VIF_UNPACK_V4_32 << VIF_UNPACK_FORMAT_SHIFT | VIF_UNPACK_TO_BUFFER | VIF_UNPACK_UNSIGNED)
#define VIF_UNPACK_V1_TO_BUFFER (VIF_CODE_UNPACK | VIF_UNPACK_S_32 << VIF_UNPACK_FORMAT_SHIFT | VIF_UNPACK_TO_BUFFER | VIF_UNPACK_UNSIGNED)
// The two VU1 buffers the batches alternate between: their bases sum to VU1_BUFFER_BASE_SUM, so
// the other buffer's base is that minus the current one (g_vu1BufferBase).
#define VU1_BUFFER_FIRST_BASE 0x28
#define VU1_BUFFER_BASE_SUM 0x23C
// Where the outline color goes in a buffer: the RGBAQ word of the outline's state packet (TOP+0x18).
#define PART_OUTLINE_COLOR_ADDRESS 0x1A
#define VIF_CYCLE_EVERY_FOURTH 4     // STCYCL's write length 4: an unpack fills one quadword of four
#define PACKET_MEMORY_TAG 0x1A       // AllocateQuadwordBuffer's kind for these packets [inference]
// Builds the two cached lighting packets of a lit strip (kind 0) of a part that is not skinned,
// which DrawModelPart sends by reference for a cache-lit part (MeshRangeCache has this layout):
// each unpacks one V4-8 color a vertex (the vertices are 4 quadwords apart, so one write in four)
// and starts a finishing microprogram. The first fills each vertex's quadword 1; the second its
// quadword 2, plus as much again at the strip's second address. The colors are written into the
// packets later through the two unpack cursors.
void BuildPartVifPackets(ModelPart* part, ModelStrip* strip, PartPackets* packets)
{
    PacketWriter writer;
    s32 vertexCount;

    if (strip->mesh->kind != 0) return;
    if (part->skinned != 0) return;
    InitPacketWriter(&writer);
    vertexCount = (strip->unpack->off[1] - strip->unpack->off[0]) / 4;
    AllocateQuadwordBuffer(&writer, (u32)((vertexCount + 7) / 4), PACKET_MEMORY_TAG);
    WriteVifStcycl(&writer, 1, VIF_CYCLE_EVERY_FOURTH);
    ReserveVifUnpack(&writer, VIF_UNPACK_V4_8, vertexCount, strip->unpack->off[0] + 1, 0, (u8**)&packets->firstUnpackCursor);
    WriteVifStcycl(&writer, 1, 1);
    WriteVifMscal(&writer, g_litBatchFinishProgram);
    DetachPacketBuffer(&writer, (u32*)&packets->firstQwc, (u8**)&packets->firstBuffer);
    AllocateQuadwordBuffer(&writer, (u32)((vertexCount + 4) / 2), PACKET_MEMORY_TAG);
    WriteVifStcycl(&writer, 1, VIF_CYCLE_EVERY_FOURTH);
    ReserveVifUnpack(&writer, VIF_UNPACK_V4_8, vertexCount, strip->unpack->off[0] + 2, 0, (u8**)&packets->secondUnpackCursor);
    WriteVifStcycl(&writer, 1, 1);
    ReserveVifUnpack(&writer, VIF_UNPACK_V4_8, vertexCount, strip->unpack->off[1], 0, 0);
    WriteVifMscal(&writer, g_litBatchSecondFinishProgram);
    DetachPacketBuffer(&writer, (u32*)&packets->secondQwc, (u8**)&packets->secondBuffer);
}

// Starts the object's attachments (when the object starts): each part's animator is bound and the
// part's DMA chain is built into its 0x28-byte record, then each link record's oscillator (found
// by the record's id near the object) is attached to the object at the record's part.
void StartAttachments(AttachmentBlock* self, PlacedObject* ctx)
{
    for (s32 i = 0; i < self->partCount; i++) {
        ModelPart* part = self->parts + i;
        CursorAnimator* animator = part->animator;
        if (animator != 0) {
            animator->methods->bind(animator);
        }
        BuildAttachmentDmaChain(self, part, self->chainData + i * 0x28, ctx);
    }
    for (ModelLink* link = self->links; link != 0; link = link->next) {
        void* oscillator = FindFirstObjectById(ctx->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, link->id, ctx);
        if (oscillator != 0) {
            AttachPartToOscillator((Oscillator*)oscillator, ctx, (NodeAttachment*)link->part);
        }
    }
}

// Binds each attachment target to the object its key names (found near the owner): the target
// keeps the owner's frame expressed in that object's space, the inverse of the object's frame
// times the owner's.
void BindAttachmentTargets(AttachmentTargets* self, PlacedObject* ctx)
{
    Mat4A ownerFrame;
    Mat4A targetInverse;
    s32 i;

    for (i = 0; i < self->count; i++) {
        AttachmentTarget* entry = &self->elems[i];
        TargetObject* found = (TargetObject*)FindNearestObjectById(ctx->world, self->keys[i], ctx);
        entry->target = found;
        if (found != 0) {
            BuildMatrixFromRotationAndTranslation(&ctx->worldPos, &ctx->worldRot, &ownerFrame);
            InvertRigidTransform(&entry->target->worldPos, &entry->target->worldRot, (Quad16*)&targetInverse);
            entry->m = MultiplyMatrices(targetInverse, ownerFrame);
        }
    }
}

// AnimCursor::flags bit 2, set by the level stream: the animator moves the part's own data, so a
// copied object needs its own copy of the part [inference].
#define ANIM_CURSOR_FROM_STREAM 4

// What CopyAttachmentPart copies: a part's strips (their packets and their extra pointers into
// them) and the 0x28-byte record built for the part.
struct PartRecord {
    u8 pad00[0x04];
    u8* packets;            // 0x04: 0x30 bytes an entry
};

// Moves a pointer (held as a word) that points into the block at `from` (`size` bytes) to the same
// place in the block at `to`.
static inline void MovePointerInto(s32* p, u8* from, s32 size, u8* to)
{
    if (p != 0 && !((u8*)*p < from) && (u8*)*p < from + size) {
        *p = (s32)((u8*)*p + (to - from));
    }
}

// Copies an object's attachment block from src (when an object is cloned), giving the copy its
// own target, weight and record tables, its own parts when one of them has a stream-driven
// animator or a link record, and its own link records (owned by owner and pointed at the copy's
// parts); then copies each part's own data (CopyAttachmentPart).
void CopyAttachmentBlock(AttachmentCopy* self, PlacedObject* owner, void* src)
{
    s32 i = 0;
    ModelLink** tail;
    CopyMemory(self, src, 0x58); // the whole block (AttachmentCopy names its fields up to 0x54)
    self->animatorCount = 0;
    self->targets = (AttachmentTarget*)AllocateZeroedFrontMemory(self->targetCount * sizeof(AttachmentTarget));
    self->weights = (f32*)CopyToFrontMemory(self->weightCount << 2, self->weights);
    self->poses = (ModelPartState*)CopyToFrontMemory(self->count * 0x28, self->poses);
    ModelPart* oldParts = self->parts;
    for (; i < self->count; i++) {
        ModelPart* part = &self->parts[i];
        if ((part->animator && (part->animator->cursor.flags & ANIM_CURSOR_FROM_STREAM)) || part->link) {
            self->parts = (ModelPart*)CopyToFrontMemory(self->count * sizeof(ModelPart), self->parts);
            break;
        }
    }
    // The link records, copied in order into a fresh list.
    tail = &self->head;
    for (ModelLink* source = self->head; source != 0; ) {
        ModelLink* copy = (ModelLink*)CopyToFrontMemory(sizeof(ModelLink), source);
        copy->owner = owner;
        MovePointerInto((s32*)&copy->part, (u8*)oldParts, self->count * sizeof(ModelPart), (u8*)self->parts);
        copy->part->link = copy;
        *tail = copy;
        tail = &copy->next;
        source = copy->next;
    }
    *tail = 0;
    for (i = 0; i < self->count; i++) {
        CopyAttachmentPart(self, &self->parts[i], (u8*)self->poses + i * 0x28);
    }
    CollectNonNullRefs((RefOwner*)self);
}

// Copies an attachment's model part into front memory: its packet table and, when the part is
// animated or linked, its strips, animator and packets, moving the queued mesh strips, node links
// and attachment streams into the copies; then builds each strip's VIF packets.
void CopyAttachmentPart(AttachmentCopy* owner, void* partArg, void* recordArg)
{
    ModelPart* part = (ModelPart*)partArg;
    PartRecord* record = (PartRecord*)recordArg;
    record->packets = (u8*)CopyToFrontMemory(part->nstrips * 0x30, record->packets);
    if (part->animator != 0) {
        owner->animatorCount++;
    }
    s32 animated = part->animator != 0 && (part->animator->cursor.flags & ANIM_CURSOR_FROM_STREAM) != 0;
    s32 linked = part->link != 0;
    s32 queuedBefore;
    // The animator's frame links are queued again against the copied strips.
    if (animated || linked) {
        queuedBefore = g_meshQueueCount;
        part->strips = (ModelStrip*)CopyToFrontMemory(part->nstrips * sizeof(ModelStrip), part->strips);
        if (part->animator != 0) {
            part->animator = (CursorAnimator*)CopyToFrontMemory(GetAnimatorSize(part->animator->type), part->animator);
            AnimCursor* cursor = &part->animator->cursor;
            FrameLink* links = cursor->links;
            cursor->links = 0;
            for (FrameLink* link = links; link != 0; link = link->next) {
                FrameTarget* target = link->dst;
                if (link->src != 0) {
                    QueueMeshStrip((StripMesh*)cursor->record, link->src, target->dstAddr, target->count, target->flag, cursor);
                } else {
                    QueueNodeLink(target->dstAddr, target->count, cursor);
                }
            }
        }
    }
    for (s32 i = 0; i < part->nstrips; i++) {
        ModelStrip* strip = &part->strips[i];
        u8* packets = record->packets + i * 0x30;
        // Each of the strip's three packets is copied; the strips queued into the old packet are
        // queued again (once) into the copy, against the mesh strip their source lies in, and the
        // attachment streams' pointers follow.
        if (animated || linked) {
            for (s32 j = 0; j < 3; j++) {
                u8* old = strip->addr[j];
                if (old != 0) {
                    s32 size = strip->qwc[j] << 4;
                    u8* end = old + size;
                    strip->addr[j] = (u8*)CopyToFrontMemory(size, old);
                    for (s32 k = 0; k < queuedBefore; k++) {
                        FrameTarget* queuedOld = &g_meshQueueEntries[k];
                        if (!((u8*)queuedOld->dstAddr < old) && (u8*)queuedOld->dstAddr < end) {
                            s32 alreadyRequeued = 0;
                            for (s32 m = queuedBefore; m < g_meshQueueCount; m++) {
                                FrameTarget* queued = &g_meshQueueEntries[m];
                                if (queued->dstAddr == queuedOld->dstAddr) {
                                    alreadyRequeued = 1;
                                    break;
                                }
                            }
                            if (alreadyRequeued == 0) {
                                FrameSource* source = 0;
                                for (s32 n = 0; n < strip->mesh->nstrips; n++) {
                                    FrameSource* candidate = &strip->mesh->strips[n];
                                    u32 limit = (u32)candidate->base + ((strip->mesh->frameCount * candidate->stride) << 4);
                                    if (!((u32)queuedOld->value < (u32)candidate->base) && (u32)queuedOld->value < limit) {
                                        source = candidate;
                                        break;
                                    }
                                }
                                QueueMeshStrip(strip->mesh, source, queuedOld->dstAddr, queuedOld->count, queuedOld->flag, 0);
                            }
                        }
                    }
                    RemapMeshQueueValues(queuedBefore, size, old, strip->addr[j]);
                    if (linked) {
                        strip->extra = (StripExtra*)CopyToFrontMemory(sizeof(StripExtra), strip->extra);
                        MovePointerInto(&strip->extra->positions, old, strip->qwc[j] << 4, strip->addr[j]);
                        for (s32 k = 0; k < 4; k++) {
                            MovePointerInto(&strip->extra->secondStreamTags[k], old, strip->qwc[j] << 4, strip->addr[j]);
                            MovePointerInto(&strip->extra->firstStreamTags[k], old, strip->qwc[j] << 4, strip->addr[j]);
                            MovePointerInto(&strip->extra->streamData[k], old, strip->qwc[j] << 4, strip->addr[j]);
                        }
                    }
                }
            }
        }
        BuildPartVifPackets(part, strip, (PartPackets*)packets);
    }
}

// Per-frame update of an object's animators: steps every animator in the object's list that the
// frame claims (its slot 2, with the frame time), then evaluates the oscillator of each step on
// the owner's list from firstStep.
void UpdateAttachments(AnimatorOwner* self, PlacedObject* sub, f32 frameTime)
{
    AnimatorStep* step;
    s32 i;

    for (i = 0; i < sub->elemCount; i++) {
        step = ((AnimatorStep**)sub->elems)[i];
        if (ClaimAnimatorStep((CursorAnimator*)step) != 0) {
            AnimatorStepFn advance = step->vtbl[2];
            if (advance != 0) {
                advance(step, frameTime);
            }
        }
    }
    for (step = self->firstStep; step != 0; step = step->nextStep) {
        EvaluateOscillator(step->oscillator);
    }
}

// The update method that applies the object's link constraint: when its link record follows an
// object (LINK_FOLLOW) and has a second one, SolveTwoBoneChain is run on the followed object.
void UpdateLinkConstraint(PlacedObject* self)
{
    LinkRecord* link = self->linkRecord;
    if (link && (link->flags & LINK_FOLLOW) && link->second) SolveTwoBoneChain((PlacedObject*)link->followed);
}

// Updates the frames of the object's attachments: from the inverse of the object's own and its
// parent's rigid transform, each attachment gets its matrix in the object's space.
void UpdateAttachmentFrames(PlacedObject* self, ParentFrame* parent)
{
    Mat4A toObject;
    Mat4A toParent;
    Mat4A attachedFrame;
    Mat4A inObjectSpace;
    s32 i;
    FramedAttachmentList* list = (FramedAttachmentList*)self->model;

    if (list->count > 0) {
        InvertRigidTransform(&self->worldPos, &self->worldRot, (Quad16*)&toObject);
        if (parent != 0) {
            InvertRigidTransform(&parent->pos, &parent->rot, (Quad16*)&toParent);
        } else {
            toParent = toObject;
        }
        // Each attachment's matrix in the object's space: from its own drawn matrix relative to the
        // parent when it has one, else from its world placement.
        for (i = 0; i < list->count; i++) {
            FramedAttachment* entry = &list->items[i];
            if (entry->obj != 0) {
                entry->obj->vt->f(entry->obj);
                LinkRecord* link = entry->obj->link;
                if (link != 0 && (link->flags & LINK_OWN_DRAW_QUADS) && link->hasDrawQuads != 0) {
                    attachedFrame = *(Mat4A*)link->quads;
                    inObjectSpace = MultiplyMatrices(toParent, attachedFrame);
                } else {
                    BuildMatrixFromRotationAndTranslation((const Vec4*)entry->obj->worldPos, (const Mat3*)entry->obj->worldRot, &attachedFrame);
                    inObjectSpace = MultiplyMatrices(toObject, attachedFrame);
                }
                entry->ownerSpaceMatrix = MultiplyMatrices(inObjectSpace, entry->offsetMatrix);
            }
        }
    }
}

struct ModelDmaQuadword { u64 data; u64 address; };
// A strip's cached lighting packets (BuildPartVifPackets; DrawModelPart's MeshRangeCache).
struct DmaPacketRow { s32 firstQwc; u8* firstBuffer; s32 firstUnpackCursor; s32 secondQwc; u8* secondBuffer; u8 pad14[0x30 - 0x14]; };
// A part's 0x28-byte record (DrawModelPart's PartLightCache): its strips' packet rows, and the two
// prebuilt chains, one for each VU1 buffer the part's first batch can start in.
struct AttachmentDmaResult { u8 pad0[4]; DmaPacketRow* packets; u8 pad8[0x18 - 8]; s32 qwc[2]; u8* addr[2]; };

// Builds (when the object starts) the prebuilt DMA chains DrawModelPart calls for a part drawn
// unlit or with cached lights: only for a part with no skinning, no morph weights and no bones.
// For each of the two VU1 buffers the part's first batch can start in, a chain sends each strip's
// packets (called when the part is linked) and each outline with the default color, every
// batch after the first in the other buffer; a part of one batch uses the first chain for both.
void BuildAttachmentDmaChain(void* modelArg, void* partArg, void* recordArg, void* ctx)
{
    AttachmentCopy* model = (AttachmentCopy*)modelArg;
    ModelPart* part = (ModelPart*)partArg;
    AttachmentDmaResult* record = (AttachmentDmaResult*)recordArg;
    PacketWriter writer;
    ModelDmaQuadword colorWrite;
    s32 pass;
    s32 i, k;
    s32 batchCount;
    s32 bufferBase;

    InitPacketWriter(&writer);
    if (part->skinned) return;
    if (!record) return;
    if (model->weightCount) return;
    for (i = 0; i < part->nstrips; i++) {
        if (part->strips[i].nbones) return;
    }
    for (k = 0; k < part->noutlines; k++) {
        if (part->outlines[k].nbones) return;
    }
    for (pass = 0; pass < 2; pass++) {
        // The base before the first batch: the first batch flips it to 0x28 in pass 0 and to the
        // other buffer in pass 1.
        bufferBase = VU1_BUFFER_BASE_SUM - VU1_BUFFER_FIRST_BASE;
        PushBackMemoryMark();
        AllocateTempPacketBuffer(&writer, 0x1000);
        batchCount = 0;
        if (pass == 0) bufferBase = VU1_BUFFER_FIRST_BASE;
        for (i = 0; i < part->nstrips; i++) {
            ModelStrip* strip = &part->strips[i];
            DmaPacketRow* row = &record->packets[i];
            bufferBase = VU1_BUFFER_BASE_SUM - bufferBase;
            if (batchCount++ > 0) {
                BeginDmaTag(&writer);
                WriteVifBaseOffset(&writer, bufferBase, 0);
                CloseDmaTag(&writer);
            }
            switch (strip->mesh->kind) {
            case 0:
                AddDmaRefTag(&writer, strip->qwc[0], strip->addr[0]);
                if (part->link) {
                    AddDmaCallTag(&writer, strip->addr[2]);
                } else {
                    AddDmaRefTag(&writer, strip->qwc[2], strip->addr[2]);
                }
                AddDmaRefTag(&writer, row->firstQwc, row->firstBuffer);
                AddDmaRefTag(&writer, row->secondQwc, row->secondBuffer);
                break;
            case 1:
            case 4: case 5: case 6: case 7: case 8: case 9: case 10:
                if (part->link) {
                    AddDmaCallTag(&writer, strip->addr[0]);
                } else {
                    AddDmaRefTag(&writer, strip->qwc[0], strip->addr[0]);
                }
                break;
            }
        }
        for (k = 0; k < part->noutlines; k++) {
            ModelOutline* outline = &part->outlines[k];
            bufferBase = VU1_BUFFER_BASE_SUM - bufferBase;
            BeginDmaTag(&writer);
            if (batchCount++ > 0) WriteVifBaseOffset(&writer, bufferBase, 0);
            colorWrite.address = 1;
            colorWrite.data = PackRgbaq(g_defaultOutlineColor.a, g_defaultOutlineColor.r, g_defaultOutlineColor.g, g_defaultOutlineColor.b);
            CopyWordsToWriter(&writer, 0xC, 1, (u32*)&colorWrite, PART_OUTLINE_COLOR_ADDRESS);
            CloseDmaTag(&writer);
            AddDmaRefTag(&writer, outline->qwc, outline->addr);
        }
        AddDmaReturnTag(&writer);
        DetachPacketBufferCopy(&writer, &record->qwc[pass], 0, (void**)&record->addr[pass], 0x19);
        PopBackMemoryMark();
        if (batchCount < 2) {
            record->qwc[1] = record->qwc[0];
            record->addr[1] = record->addr[0];
            return;
        }
    }
}

// Switches to the other VU1 buffer and writes its BASE and OFFSET into the frame's VIF packet
// (for a batch drawn outside DrawModelPart, keeping its alternation [inference]).
void FlipVifBaseOffset(void)
{
    s32 base = VU1_BUFFER_BASE_SUM - g_vu1BufferBase;
    g_vu1BufferBase = base;
    WriteVifBaseOffset(&g_vifPacketWriter, base, 0);
}

// The part drawer DrawPlacedObjectParts runs for each 0x70-byte part of a placed object (ModelPart): it
// writes the part's header block, its bone matrices and weights and the DMA references of its
// strips and outlines.
struct ModelBone { u8 pad0[0x50]; Mat4 m; };
struct PartSkin {
    u8 pad0[4];
    ModelBone* bones;     // 0x04
    u8 pad8[0x38 - 0x8];
    u32 flags;              // 0x38: 1 hides the outlines, 2 draws them in r, g, b, a (DrawModelPart)
    u8 r, g, b, a;          // 0x3C: the outline color with flag 2
    s32 count;              // 0x40
    s32* words;             // 0x44
};
struct MeshRangeCache {
    s32 firstQwc;           // 0x00: a cached packet DrawModelPart sends by reference (its size in
    u8* firstPacket;        // 0x04  quadwords and address) when the lights did not change (mode 0)
    u32* firstColors;       // 0x08: where CaptureStaticLighting writes the first packet's colors
    s32 secondQwc;          // 0x0C: and one it sends then and when only some changed (mode 1)
    u8* secondPacket;       // 0x10
    u32* secondColors;      // 0x14: the same for the second packet
    f32 lastTime;           // 0x18
    s32 count;              // 0x1C
    void* nodes[4];         // 0x20
};
// DrawModelPart's view of a part's state record (ModelPartState, ModelPose).
struct PartLightCache {
    u8 pad0[4];
    MeshRangeCache* items;  // 0x04
    s32 lightFrame;         // 0x08: ModelPartState::lightFrame
    s32 lightCount;         // 0x0C
    u8 pad10[0x18 - 0x10];
    s32 chainQwc;           // 0x18: the first prebuilt chain's size (BuildAttachmentDmaChain), 0 for none
    u8 pad1C[0x20 - 0x1C];
    void* refs[2];          // 0x20
};
struct PartOwnerClass { u8 pad0[8]; u32 flags; };
struct PartOwner { PartOwnerClass* cls; u8 pad4[0x410 - 4]; s32 usesLightCache; };
struct PartDrawRequest {
    u8 pad0[0x10];
    Mat4A m;                // 0x10
    f32 outerFade;          // 0x50: the request's outer fade (ScaledTransform::outerFade), the header's alphaScale
    f32 alpha;              // 0x54: its inner fade (times the outer one), the outlines' alpha
    u8 pad58[8];
    Quad16 center;          // 0x60
    PartOwner* owner;       // 0x70
    PartSkin* skin;         // 0x74
    ModelPart* part;        // 0x78
    PartLightCache* cache;  // 0x7C
};
struct PartHeaderBatch {
    Mat4A m;                // 0x00
    Mat4A inverse;          // 0x40: m's rigid inverse
    QuadP fog;              // 0x80
    f32 alphaScale;         // 0x90: the request's outerFade, at VertexBatch::alphaScale's place in the same
                            // header: B_ScaleBaseColors multiplies each vertex's alpha by it
    s32 mode;               // 0x94
    s32 cullBackfaces;      // 0x98: 1 drops the triangles facing away (B_CullBackface, TOP+9.z)
    s32 lightCount;         // 0x9C
    union {
        Quad16 center;      // 0xA0
        struct { f32 pad[3]; f32 worldValue; } w; // 0xAC: 1.0 for a part with flag 4, else World::value
    };
};
// The header batch's size in quadwords (PartHeaderBatch).
#define PART_HEADER_QWORDS 0xB

struct ModelVifQuadword { u64 lo; u64 hi; };
struct VifPacketWriter {
    // Opens a CNT tag whose count Close fills in.
    static u32* Open(PacketWriter* w)
    {
        u32* tag = (u32*)w->cur;
        *(u64*)w->cur = DMA_TAG_CNT;
        w->cur += 16;
        return tag;
    }
    // A CNT tag of one quadword (its four VIF codes follow).
    static void Cnt1(PacketWriter* w)
    {
        *(u64*)w->cur = DMA_TAG_CNT | 1;
        w->cur += 16;
    }
    static void Word(PacketWriter* w, u32 v)
    {
        *(u32*)w->cur = v;
        w->cur += 4;
    }
    static void Copy(PacketWriter* w, void* src, s32 size)
    {
        WordCopy::Words(w->cur, src, size >> 2);
        w->cur += size;
    }
    // Pads the packet with NOPs to a quadword.
    static void Pad(PacketWriter* w)
    {
        while (w->curU & 0xF) {
            *(u32*)w->cur = 0;
            w->cur += 4;
        }
    }
    static void Close(PacketWriter* w, u32* tag)
    {
        *tag |= ((w->cur - (u8*)tag) >> 4) - 1;
    }
    static void Refs(PacketWriter* w, s32 qwc, void* addr)
    {
        *(u64*)w->cur = (s64)(qwc | DMA_TAG_REFS) | ((s64)addr << 32);
        w->cur += 16;
    }
    static void Call(PacketWriter* w, void* addr)
    {
        *(u64*)w->cur = ((s64)addr << 32) | DMA_TAG_CALL;
        w->cur += 16;
    }
    // A quadword of its own that starts a microprogram (mscal is VIF_CODE_MSCAL or _MSCALF),
    // followed by the code `then` and two NOPs.
    static void StartMicroprogram(PacketWriter* w, u32 mscal, u8* program, u32 then)
    {
        Cnt1(w);
        Word(w, ((u32)program >> 3) | mscal);
        Word(w, then);
        Word(w, 0);
        Word(w, 0);
    }
    // A V4-32 unpack of num quadwords to addr (flags 0xC000), followed by the data.
    static void UnpackV4(PacketWriter* w, void* src, s32 num, u32 addr)
    {
        *(u32*)w->cur = (num << 16) | addr | VIF_UNPACK_V4_TO_BUFFER;
        w->cur += 4;
        Copy(w, src, num << 4);
    }
    // An unpack of size bytes with its command word and address.
    static void UnpackAt(PacketWriter* w, void* src, s32 size, u32 cmd, u32 addr)
    {
        Word(w, cmd | addr);
        Copy(w, src, size);
    }
};
// The alpha a model is drawn with: up to 0x40 as it is, 0x41 to 0x7F as 0x40, and 0x80 or more as
// 0x80.
static inline u8 LimitModelAlpha(u8 a)
{
    if (a <= 0x40) {
        return a;
    }
    if ((s8)a >= 0) {
        return 0x40;
    }
    return 0x80;
}
// Draw callback of one model part (queued by QueuePlacedObjectModelParts): builds the DMA/VIF
// packets that draw the part's strips and outlines. Parts, in order:
//  1. Header batch: the part's matrix and its inverse, fog and the sphere center.
//  2. Lighting mode header.mode, from the part's flags and its light cache: -1 unlit; 4 the part
//     has its own light, or is skinned (lights collected for the sphere); 2 no cache, collect
//     fresh; 0 cache still valid and no dynamic light reaches the part (reuse the cached count);
//     1 cache valid plus dynamic lights; 3 cache stale, recollect and stamp it with the frame
//     (2 when only dynamic lights were found). The collected lights are in lights[], the static
//     ones first.
//  3. Range records (collected when part->flags & 3 and the object has no per-strip cache): the
//     records in reach of the sphere are queued after each strip that passes the sphere test.
//  4. Fast path: with a cache holding prebuilt chains (cache->chainQwc), unlit or cache-lit, an
//     unskinned part sends only the header and calls the cached packet built for the current VU1
//     buffer; it leaves g_vu1BufferBase on the buffer the part's last batch used. It is skipped
//     when any strip's cache was used this game tick (goes to the slow path).
//  5. Strips: each opens a packet with its bone matrices and skin words, then by its mesh's kind
//     sends the strip's packets and, for kind 0, the lights per mode (refs to each light's data
//     and microprogram starts with the lit-batch programs); kinds 1, 6-10 send the data only;
//     kinds 4 and 5 are sent and then skip the range records.
//  6. Outlines (skipped when the skin hides them or the alpha is <= 0): each opens a packet with
//     its bones and skin, the outline color (the skin's, or the default color
//     g_defaultOutlineColor) with its alpha scaled by the request's alpha, and refs the outline's
//     packet.
// Packet data is either called (shared in front memory when part->link) or sent by reference.
void DrawModelPart(PartDrawRequest* self)
{
    PartHeaderBatch header;
    void* lights[128];
    void* rangeRecords[16];
    ModelVifQuadword quad; // the strip's center in view space, then the outlines' color
    s32 staticLightCount;
    s32 lightCount;
    s32 rangeRecordCount;
    ModelPart* part = self->part;
    PartOwner* owner = self->owner;
    PartLightCache* cache = self->cache;
    PartSkin* skin = self->skin;
    s32 useCache;
    s32 batchCount;
    s32 i;
    s32 outlineIndex;
    u32* tag;
    ModelStrip* strip;
    MeshRangeCache* stripCache;
    f32 stripRadius;

    // 1. The header batch.
    header.m = self->m;
    InvertRigidTransform(&self->m.m[3], &self->m, (Quad16*)&header.inverse);
    header.fog = part->fog;
    staticLightCount = 0;
    lightCount = 0;
    // 2. The lighting mode and the lights.
    if (part->lit != 0) {
        if (part->portraitArc != 0) {
            lightCount = 1;
            staticLightCount = 1;
            lights[0] = part->portraitArc->light;
            header.center = self->center;
            header.mode = 4;
            header.lightCount = 2;
        } else if (part->skinned != 0) {
            header.lightCount = CollectLightsForSphere(g_currentWorld, (const Vec4*)&self->center, part->radius, 1, 0x80, &staticLightCount, &lightCount, (LightObject**)lights);
            header.center = self->center;
            header.mode = 4;
        } else if (cache == 0) {
            header.lightCount = CollectLightsForSphere(g_currentWorld, (const Vec4*)&self->center, part->radius, 3, 0x80, &staticLightCount, &lightCount, (LightObject**)lights);
            header.mode = 2;
        } else if (cache->lightFrame >= g_lightingChangeFrame) {
            if (g_lightCount != 0) {
                header.lightCount = CollectLightsForSphere(g_currentWorld, (const Vec4*)&self->center, part->radius, 2, 0x80, 0, &lightCount, (LightObject**)lights);
            }
            if (lightCount != 0) {
                header.mode = 1;
                if (header.lightCount < cache->lightCount) {
                    header.lightCount = cache->lightCount;
                }
            } else {
                header.mode = 0;
                header.lightCount = cache->lightCount;
            }
        } else {
            header.lightCount = CollectLightsForSphere(g_currentWorld, (const Vec4*)&self->center, part->radius, 7, 0x80, &staticLightCount, &lightCount, (LightObject**)lights);
            if (staticLightCount == 0 && lightCount > 0) {
                header.mode = 2;
            } else {
                header.mode = 3;
                cache->lightFrame = g_frameCount;
            }
            cache->lightCount = header.lightCount;
        }
    } else {
        header.mode = -1;
        header.lightCount = 2;
    }

    // 3. The range records in reach, unless the object caches them per strip.
    useCache = cache != 0 && (owner->cls->flags & 2) && owner->usesLightCache != 0;
    rangeRecordCount = 0;
    if (!useCache && (part->flags & 3)) {
        CollectRangeRecordsInReach(g_currentWorld, &self->center, 0x10, &rangeRecordCount, (RangeRecord**)rangeRecords, part->radius);
    }
    header.alphaScale = self->outerFade;
    header.cullBackfaces = 1;
    if (part->flags & 4) {
        header.w.worldValue = 1.0f;
    } else {
        header.w.worldValue = g_currentWorld->value;
    }
    batchCount = 0;

    // 4. The fast path: the header, then a call of the cached packet built for this VU1 buffer.
    if (cache != 0 && cache->chainQwc != 0 && (header.mode == -1 || header.mode == 0)
        && (useCache || rangeRecordCount == 0) && !(skin->flags & 3)) {
        if (useCache) {
            for (i = 0; i < part->nstrips; i++) {
                MeshRangeCache* earlier = &cache->items[i];
                if (earlier->count != 0 && earlier->lastTime == g_gameClock.time) {
                    goto slow;
                }
            }
        }
        {
            s32 inSecondBuffer = g_vu1BufferBase != VU1_BUFFER_FIRST_BASE;
            g_vu1BufferBase = VU1_BUFFER_BASE_SUM - g_vu1BufferBase;
            tag = VifPacketWriter::Open(&g_vifPacketWriter);
            VifPacketWriter::Word(&g_vifPacketWriter, g_vu1BufferBase | VIF_CODE_BASE);
            VifPacketWriter::Word(&g_vifPacketWriter, VIF_CODE_OFFSET);
            VifPacketWriter::UnpackV4(&g_vifPacketWriter, &header, PART_HEADER_QWORDS, 0);
            VifPacketWriter::Pad(&g_vifPacketWriter);
            VifPacketWriter::Close(&g_vifPacketWriter, tag);
            VifPacketWriter::Call(&g_vifPacketWriter, cache->refs[inSecondBuffer]);
            // Each batch flipped the buffer: an even count ends back where it started.
            if ((part->nstrips + part->noutlines) & 1) {
                return;
            }
            g_vu1BufferBase = VU1_BUFFER_BASE_SUM - g_vu1BufferBase;
            return;
        }
    }
slow:
    // 5. The strips, each in the other VU1 buffer from the last.
    for (i = 0; i < part->nstrips; i++) {
        s32 k;
        s32 j;
        s32 skinWordCount;
        strip = &part->strips[i];
        if (cache != 0) {
            stripCache = &cache->items[i];
        } else {
            stripCache = 0;
        }
        g_vu1BufferBase = VU1_BUFFER_BASE_SUM - g_vu1BufferBase;
        tag = VifPacketWriter::Open(&g_vifPacketWriter);
        batchCount++;
        VifPacketWriter::Word(&g_vifPacketWriter, g_vu1BufferBase | VIF_CODE_BASE);
        VifPacketWriter::Word(&g_vifPacketWriter, VIF_CODE_OFFSET);
        if (batchCount == 1) {
            VifPacketWriter::UnpackV4(&g_vifPacketWriter, &header, PART_HEADER_QWORDS, 0);
        }
        if (strip->nbones > 0) {
            u32 addr = strip->unpack->off[2];
            for (k = 0; k < strip->nbones; k++) {
                VifPacketWriter::UnpackAt(&g_vifPacketWriter, &skin->bones[strip->bones[k]].m, sizeof(Mat4), VIF_UNPACK_V4_TO_BUFFER | (4 << 16), addr);
                addr += 4;
            }
        }
        skinWordCount = skin->count;
        if (skinWordCount > 0) {
            VifPacketWriter::UnpackAt(&g_vifPacketWriter, skin->words, skinWordCount << 2, (skinWordCount << 16) | VIF_UNPACK_V1_TO_BUFFER, strip->unpack->off[3]);
        }
        VifPacketWriter::Pad(&g_vifPacketWriter);
        VifPacketWriter::Close(&g_vifPacketWriter, tag);

        // The strip's packets by its mesh's kind; a lit strip (kind 0) adds its lights by mode.
        switch (strip->mesh->kind) {
        case 0:
            VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[0], strip->addr[0]);
            switch (header.mode) {
            // Cached lights only: the cached light packets.
            case 0:
                if (part->link) {
                    VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[2]);
                } else {
                    VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[2], strip->addr[2]);
                }
                VifPacketWriter::Refs(&g_vifPacketWriter, stripCache->firstQwc, stripCache->firstPacket);
                VifPacketWriter::Refs(&g_vifPacketWriter, stripCache->secondQwc, stripCache->secondPacket);
                break;
            // Cached lights plus dynamic ones: the dynamic lights' packets after the cached second
            // packet.
            case 1:
                VifPacketWriter::Refs(&g_vifPacketWriter, stripCache->secondQwc, stripCache->secondPacket);
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[1], strip->addr[1]);
                for (k = 0; k < lightCount; k++) {
                    ConeVolume* light = (ConeVolume*)lights[k];
                    VifPacketWriter::Refs(&g_vifPacketWriter, light->packetSize, light->packet);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_litBatchSecondProgram, VIF_CODE_FLUSHE);
                if (part->link) {
                    VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[2]);
                } else {
                    VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[2], strip->addr[2]);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_litBatchFinishProgram, VIF_CODE_FLUSHE);
                break;
            // Fresh lights (or the part's own): every light's packet.
            case 2:
            case 4:
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[1], strip->addr[1]);
                for (k = 0; k < lightCount; k++) {
                    ConeVolume* light = (ConeVolume*)lights[k];
                    VifPacketWriter::Refs(&g_vifPacketWriter, light->packetSize, light->packet);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_litBatchSecondProgram, VIF_CODE_FLUSHE);
                if (part->link) {
                    VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[2]);
                } else {
                    VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[2], strip->addr[2]);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCALF, g_litBatchFinishProgram, 0);
                break;
            // Recollected: the static lights, then (the FLUSHE raising an interrupt) a light capture
            // record of where this batch's lit colors sit in VU1 memory, from which
            // CaptureStaticLighting fills the strip's cache, then all the lights.
            case 3: {
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[1], strip->addr[1]);
                for (k = 0; k < staticLightCount; k++) {
                    ConeVolume* light = (ConeVolume*)lights[k];
                    VifPacketWriter::Refs(&g_vifPacketWriter, light->packetSize, light->packet);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_litBatchSecondProgram, VIF_CODE_FLUSHE | VIF_CODE_INTERRUPT);
                {
                    s32 base = g_vu1BufferBase;
                    u32* record = (u32*)g_buildLightCaptures++;
                    record[0] = ((base + strip->unpack->off[0]) << 4) + VU1_DATA_MEMORY;
                    record[1] = ((base + strip->unpack->off[1]) << 4) + VU1_DATA_MEMORY;
                    record[2] = ((base + strip->unpack->strip[3]) << 4) + VU1_DATA_MEMORY;
                    record[3] = (u32)stripCache;
                }
                if (k < lightCount) {
                    VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[1], strip->addr[1]);
                    for (k = 0; k < lightCount; k++) {
                        ConeVolume* light = (ConeVolume*)lights[k];
                        VifPacketWriter::Refs(&g_vifPacketWriter, light->packetSize, light->packet);
                    }
                    VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_litBatchSecondProgram, 0);
                }
                if (part->link) {
                    VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[2]);
                } else {
                    VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[2], strip->addr[2]);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCALF, g_litBatchFinishProgram, 0);
                break;
            }
            }
            break;
        case 1:
        case 6:
        case 7:
        case 8:
        case 9:
        case 10:
            if (part->link) {
                VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[0]);
            } else {
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[0], strip->addr[0]);
            }
            break;
        case 4:
            if (part->link) {
                VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[0]);
            } else {
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[0], strip->addr[0]);
            }
            continue;
        case 5:
            if (part->link) {
                VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[0]);
            } else {
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[0], strip->addr[0]);
            }
            continue;
        default:
            continue;
        }

        // The range records that reach the strip's sphere are queued after it.
        if (useCache) {
            if (stripCache->lastTime == g_gameTime) {
                rangeRecordCount = stripCache->count;
            } else {
                rangeRecordCount = 0;
            }
        }
        if (rangeRecordCount != 0) {
            TransformByMatrixWithW((const Quad16*)&header, &strip->pos, 1.0f, (Vec4*)&quad);
            stripRadius = strip->radius * part->radiusScale;
        }
        for (j = 0; j < rangeRecordCount; j++) {
            void* record;
            if (useCache) {
                record = stripCache->nodes[j];
            } else {
                record = rangeRecords[j];
                if (RangeRecordMatchesKinds((RangeRecord*)record, part->flags) == 0) {
                    continue;
                }
            }
            if (RangeRecordReachesSphere((RangeRecord*)record, &quad, stripRadius) != 0) {
                QueueRangeRecordPacket((RangeRecord*)record);
            }
        }
    }

    // 6. The outlines, unless hidden: each with its bones, skin words and its color scaled by the
    // alpha.
    if (skin != 0 && (skin->flags & 1)) {
        return;
    }
    if (self->alpha <= 0.0f) {
        return;
    }
    for (outlineIndex = 0; outlineIndex < part->noutlines; outlineIndex++) {
        ModelOutline* outline = &part->outlines[outlineIndex];
        s32 skinWordCount;
        if (skin != 0 && (skin->flags & 2)) {
            u8 alpha = LimitModelAlpha((s32)(skin->a * self->alpha));
            quad.hi = 1;
            quad.lo = PackRgbaq(alpha, skin->r, skin->g, skin->b);
        } else {
            quad.lo = PackRgbaq(LimitModelAlpha((s32)(g_defaultOutlineColor.a * self->alpha)), g_defaultOutlineColor.r, g_defaultOutlineColor.g, g_defaultOutlineColor.b);
            quad.hi = 1;
        }
        g_vu1BufferBase = VU1_BUFFER_BASE_SUM - g_vu1BufferBase;
        tag = VifPacketWriter::Open(&g_vifPacketWriter);
        batchCount++;
        VifPacketWriter::Word(&g_vifPacketWriter, g_vu1BufferBase | VIF_CODE_BASE);
        VifPacketWriter::Word(&g_vifPacketWriter, VIF_CODE_OFFSET);
        if (batchCount == 1) {
            VifPacketWriter::UnpackV4(&g_vifPacketWriter, &header, PART_HEADER_QWORDS, 0);
        }
        if (outline->nbones > 0) {
            u32 addr = outline->unpack[4];
            s32 k;
            for (k = 0; k < outline->nbones; k++) {
                VifPacketWriter::UnpackAt(&g_vifPacketWriter, &skin->bones[outline->bones[k]].m, sizeof(Mat4), VIF_UNPACK_V4_TO_BUFFER | (4 << 16), addr);
                addr += 4;
            }
        }
        skinWordCount = skin->count;
        if (skinWordCount > 0) {
            VifPacketWriter::UnpackAt(&g_vifPacketWriter, skin->words, skinWordCount << 2, (skinWordCount << 16) | VIF_UNPACK_V1_TO_BUFFER, outline->unpack[5]);
        }
        VifPacketWriter::UnpackV4(&g_vifPacketWriter, &quad, 1, PART_OUTLINE_COLOR_ADDRESS);
        VifPacketWriter::Pad(&g_vifPacketWriter);
        VifPacketWriter::Close(&g_vifPacketWriter, tag);
        VifPacketWriter::Refs(&g_vifPacketWriter, outline->qwc, outline->addr);
    }
}
