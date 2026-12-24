// SPDX-License-Identifier: CC0-1.0
// The vertex batch (vertex_batch.h): the packets of unlit and lit triangle strips built a vertex at a time.
#include "common.h"
#include "placed_object.h"
#include "material.h"
#include "packet_writer.h"
#include "vertex_batch.h"
#include "shapes.h"
#include "camera.h"
#include "light.h"
#include "functions/heap.h"
#include "functions/matrix.h"
#include "functions/vertex_batch.h"
#include "functions/placed_object_model.h"
#include "functions/world.h"
#include "functions/light_groups.h"
#include "functions/packet_writer.h"
#include "functions/vif_writer.h"
#include "vif_unpack.h"
#include "vif_packet_writer.h"
#include "gs_registers.h"
#include "texture_upload_packet.h"
#include "functions/camera.h"
#include "functions/memory_set.h"
#include "functions/render_frame.h"
#include "vu_programs.h"

// A position with a fourth word, as the vertex packets write them.
struct VifPoint {
    Vec3 v;
    f32 w;
};

// The headers of the unlit and the lit vertex packet, as VU1 reads them (docs/VU_MICROCODE.md): the
// addresses of the packet's parts, in quadwords. Each quadword of VU1's takes four of a header's halfwords.
struct UnlitUnpackHeader {
    u16 arrayOffset;        // the vertices, arrayStride quadwords each
    u16 frameDataOffset;
    u8 reserved0[4];
    u16 frameOffsets[4];    // the GIF tags of each of the material's passes
    u16 arrayStride;        // the quadwords of a vertex
    u8 reserved1[6];
};

struct LitUnpackHeader {
    u16 arrayOffset;
    u16 arraysEnd;          // where the lit programs' loops over the vertices stop
    u8 reserved0[4];
    u16 frameOffsets[3];
    u16 lightAccumulators;  // a quadword of light per vertex, which the programs add into
    u16 arrayStride;        // the quadwords of a vertex
    u8 reserved1[6];
};

#define VERTEX_PACKET_HEADER_QUADS (sizeof(UnlitUnpackHeader) / (4 * sizeof(u16)))

typedef char check_LitUnpackHeader[sizeof(LitUnpackHeader) == sizeof(UnlitUnpackHeader) ? 1 : -1];

// The quadwords of a vertex. The texture coordinates of a lit one take the place of its normal once it is lit; its
// third quadword is light the programs work out.
enum UnlitVertexQuad {
    UNLIT_VERTEX_TEX_COORD = 0,
    UNLIT_VERTEX_COLOR = 1,
    UNLIT_VERTEX_POSITION = 2,
};

enum LitVertexQuad {
    LIT_VERTEX_NORMAL = 0,
    LIT_VERTEX_TEX_COORD = 0,
    LIT_VERTEX_COLOR = 1,
    LIT_VERTEX_POSITION = 3,
};

VertexBatch::VertexBatch()
{
    FillMemory(&current, 0, sizeof(BatchVertex));
    FillMemory(this, 0, offsetof(VertexBatch, staticLightCount));
    Camera* camera = g_camera;
    cullBackfaces = 1;
    alphaScale = 1.0f;
    fogTerms = camera->fogTermBytes;
    staticLightCount = 0;
    lightCount = 0;
    lightingMode = LIGHTING_MODE_UNLIT;
    worldBrightness = 1.0f;
    ResetVertexBatch(this);
}

VertexBatch::~VertexBatch()
{
}

// Sets the transform of the vertices that follow.
void SetVertexBatchTransform(VertexBatch* batch, const Vec4* pos, const Mat3* rot)
{
    FlushVertexBatch(batch);
    BuildMatrixFromRotationAndTranslation(pos, rot, &batch->transform);
    InvertRigidTransform(pos, rot, &batch->rigidInverse);
}

// Chooses the static lights that reach a sphere for the batch's vertices, or none when the batch's
// material is not lit.
void SelectVertexBatchLights(VertexBatch* batch, const Vec4* center, f32 radius)
{
    if (batch->material->kind != MATERIAL_KIND_LIT) {
        batch->lightCount = 0;
        batch->lightingMode = LIGHTING_MODE_UNLIT;
        batch->staticLightCount = 0;
    } else {
        batch->brightestTone = CollectLightsForSphere(g_currentWorld, center, radius, LIGHT_GROUP_STATIC,
                                                      ARRAY_COUNT(batch->lights),
                                                       &batch->staticLightCount, &batch->lightCount, batch->lights);
        batch->lightingMode = LIGHTING_MODE_GROUPED;
    }
}

// Empties the batch: no vertices and no material.
void ResetVertexBatch(VertexBatch* batch)
{
    batch->material = NULL;
    batch->vertexCount = 0;
    FillMemory(batch->vertex, 0, sizeof(batch->vertex));
}

// Sets the material the vertices that follow are drawn with, and their color to white.
void SetVertexBatchMaterial(VertexBatch* batch, Material* material)
{
    FlushVertexBatch(batch);
    batch->material = material;
    Rgba white;
    white.word = 0xFFFFFFFF;
    SetVertexColor(batch, &white);
}

// Returns the product of two color levels of 0 to 255, rounded: 255 by 255 gives 128 (full).
static inline s32 MultiplyColorLevels(s32 a, s32 b)
{
    return (a * b + 0x100) / 0x1FE;
}

// Returns the frame a material's animator is at, 0 for a material without one.
static inline s32 GetMaterialFrame(Material* material)
{
    MaterialAnimator* animator = material->animator;
    return animator ? animator->cursor.frame : 0;
}

// Writes the packet of an unlit batch to the VIF writer: the header, the vertices' texture
// coordinates, positions and colors, and the GIF tags of the material.
void BuildUnlitVertexPacket(VertexBatch* batch)
{
    UnlitUnpackHeader* header;
    Vec3* texCoords;
    VifPoint* points;
    u8* colors;
    s32 i;
    BatchVertex* vertex;

    s32 address = VERTEX_PACKET_ARRAYS_ADDR;
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_16, VERTEX_PACKET_HEADER_QUADS, VERTEX_PACKET_HEADER_ADDR, NULL, &header);
    FillMemory(header, 0, sizeof(UnlitUnpackHeader));
    header->arrayStride = VERTEX_PACKET_UNLIT_STRIDE;
    header->arrayOffset = address;
    address += batch->vertexCount * VERTEX_PACKET_UNLIT_STRIDE;
    header->frameDataOffset = address;
    WriteVifStcycl(&g_vifPacketWriter, 1, VERTEX_PACKET_UNLIT_STRIDE);
    // The w of a position is its fog term, with 0x8000 over it for a vertex that draws nothing.
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V3_32, batch->vertexCount, header->arrayOffset + UNLIT_VERTEX_TEX_COORD, NULL,
                     &texCoords);
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, batch->vertexCount, header->arrayOffset + UNLIT_VERTEX_POSITION, NULL,
                     &points);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    for (i = 0; i < batch->vertexCount; i++) {
        vertex = &batch->vertex[i];
        texCoords->x = vertex->texCoord.x;
        texCoords->y = vertex->texCoord.y;
        texCoords->z = 1.0f;
        points->v = vertex->pos;
        points->w = vertex->noDraw != 0 ? batch->fogBase + VERTEX_W_NOT_DRAWN : batch->fogBase;
        texCoords++;
        points++;
    }
    WriteVifMscal(&g_vifPacketWriter, g_unlitBatchProjectProgram);
    WriteVifStcycl(&g_vifPacketWriter, 1, VERTEX_PACKET_UNLIT_STRIDE);
    // The material's color times the vertex's.
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_8, batch->vertexCount, header->arrayOffset + UNLIT_VERTEX_COLOR, NULL,
                     &colors);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    for (i = 0; i < batch->vertexCount; i++) {
        vertex = &batch->vertex[i];
        for (s32 channel = 0; channel < 4; channel++) {
            colors[channel] = MultiplyColorLevels(batch->material->color[channel], vertex->color.channel[channel]);
        }
        colors += 4;
    }
    // The material's GIF tags for the current frame of its animator, with the vertex count filled in.
    for (s32 passIndex = 0; passIndex < batch->material->passCount; passIndex++) {
        MaterialPass* pass = &batch->material->passes[passIndex];
        s32 copySize;
        PassGifTags* tags;
        ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, pass->frameQuadwords, address, &copySize, &tags);
        s32 frame = GetMaterialFrame(batch->material);
        CopyMemory(tags, pass->frames + frame * pass->frameQuadwords, copySize);
        tags->firstTag |= GIF_TAG_EOP | batch->vertexCount;
        tags->secondTag |= GIF_TAG_EOP;
        header->frameOffsets[passIndex] = address;
        address += pass->frameQuadwords;
    }
    WriteVifMscalf(&g_vifPacketWriter, g_unlitBatchFinishProgram);
}

// Writes the packet of a lit batch to the VIF writer: the same with normals, and with the packets of
// its lights between the programs that start and finish the lighting.
void BuildLitVertexPacket(VertexBatch* batch)
{
    LitUnpackHeader* header;
    VifPoint* points;
    Mat4* normals;
    u8* colors;
    Vec3* texCoords;
    s32 address = VERTEX_PACKET_ARRAYS_ADDR;
    s32 i;
    BatchVertex* vertex;

    // The vertices are padded to a multiple of four, as the programs light four at a time.
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_16, VERTEX_PACKET_HEADER_QUADS, VERTEX_PACKET_HEADER_ADDR, NULL, &header);
    FillMemory(header, 0, sizeof(LitUnpackHeader));
    header->arrayStride = VERTEX_PACKET_LIT_STRIDE;
    header->arrayOffset = address;
    address += batch->vertexCount * VERTEX_PACKET_LIT_STRIDE;
    header->arraysEnd = address;
    address += (ALIGN_UP(batch->vertexCount, 4) - batch->vertexCount) * VERTEX_PACKET_LIT_STRIDE;
    header->lightAccumulators = address;
    address += batch->vertexCount;
    WriteVifStcycl(&g_vifPacketWriter, 1, VERTEX_PACKET_LIT_STRIDE);
    // w is the fog's base, plus 0x8000 for a vertex that draws nothing and 0x7000 for one that does.
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, batch->vertexCount, header->arrayOffset + LIT_VERTEX_POSITION, NULL,
                     &points);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    for (i = 0; i < batch->vertexCount; i++) {
        vertex = &batch->vertex[i];
        points->v = vertex->pos;
        if (vertex->noDraw != 0) {
            points->w = batch->fogBase + VERTEX_W_NOT_DRAWN;
        } else {
            points->w = batch->fogBase + VERTEX_W_DRAWN;
        }
        points++;
    }
    WriteVifStcycl(&g_vifPacketWriter, 1, VERTEX_PACKET_LIT_STRIDE);
    // The normals go four vertices at a time, as a matrix whose first three rows are their x, y and z.
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, ALIGN_UP(batch->vertexCount, 4),
                     header->arrayOffset + LIT_VERTEX_NORMAL, NULL, &normals);
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_8, batch->vertexCount, header->arrayOffset + LIT_VERTEX_COLOR, NULL,
                     &colors);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    WriteVifMscal(&g_vifPacketWriter, g_startLightingProgram);
    for (i = 0; i < batch->vertexCount; i += 4) {
        for (s32 column = 0; column < 4; column++) {
            if (i + column < batch->vertexCount) {
                normals->m[0][column] = batch->vertex[i + column].normal.x;
                normals->m[1][column] = batch->vertex[i + column].normal.y;
                normals->m[2][column] = batch->vertex[i + column].normal.z;
            } else {
                normals->m[0][column] = normals->m[1][column] = normals->m[2][column] = 0.0f;
            }
        }
        FillMemory(normals->m[3], 0, sizeof(normals->m[3]));
        normals++;
    }
    for (i = 0; i < batch->vertexCount; i++) {
        vertex = &batch->vertex[i];
        for (s32 channel = 0; channel < 4; channel++) {
            colors[channel] = MultiplyColorLevels(batch->material->color[channel], vertex->color.channel[channel]);
        }
        colors += 4;
    }
    CloseDmaTag(&g_vifPacketWriter);
    for (s32 lightIndex = 0; lightIndex < batch->lightCount; lightIndex++) {
        AddDmaRefTag(&g_vifPacketWriter, batch->lights[lightIndex]->packetSize, batch->lights[lightIndex]->packet);
    }
    BeginDmaTag(&g_vifPacketWriter);
    WriteVifMscal(&g_vifPacketWriter, g_finishLightingProgram);
    WriteVifFlushE(&g_vifPacketWriter);
    WriteVifStcycl(&g_vifPacketWriter, 1, VERTEX_PACKET_LIT_STRIDE);
    ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V3_32, batch->vertexCount, header->arrayOffset + LIT_VERTEX_TEX_COORD, NULL,
                     &texCoords);
    WriteVifStcycl(&g_vifPacketWriter, 1, 1);
    WriteVifMscal(&g_vifPacketWriter, g_litBatchProjectProgram);
    for (i = 0; i < batch->vertexCount; i++) {
        vertex = &batch->vertex[i];
        texCoords->x = vertex->texCoord.x;
        texCoords->y = vertex->texCoord.y;
        texCoords->z = 1.0f;
        texCoords++;
    }
    // The material's GIF tags for the current frame of its animator, with the vertex count filled in.
    s32 slot = 0;
    for (s32 passIndex = 0; passIndex < batch->material->passCount; passIndex++) {
        MaterialPass* pass = &batch->material->passes[passIndex];
        s32 copySize;
        PassGifTags* tags;
        ReserveVifUnpack(&g_vifPacketWriter, VIF_UNPACK_V4_32, pass->frameQuadwords, address, &copySize, &tags);
        s32 frame = GetMaterialFrame(batch->material);
        CopyMemory(tags, pass->frames + frame * pass->frameQuadwords, copySize);
        tags->firstTag |= GIF_TAG_EOP | batch->vertexCount;
        tags->secondTag |= GIF_TAG_EOP;
        header->frameOffsets[slot++] = address;
        address += pass->frameQuadwords;
    }
    WriteVifMscalf(&g_vifPacketWriter, g_litBatchFinishProgram);
}

// The quadwords of the batch before its counts of lights, which VU1 reads as they are.
#define VERTEX_BATCH_HEADER_QUADS (offsetof(VertexBatch, staticLightCount) / 16)

#define VERTICES_PER_TRIANGLE 3

// Sends the batch to VU1 by its material's kind, and empties it. A batch of fewer than three vertices
// makes no triangle and is dropped.
void FlushVertexBatch(VertexBatch* batch)
{
    if (!batch->material) {
        return;
    }
    if (batch->vertexCount < VERTICES_PER_TRIANGLE) {
        ResetVertexBatch(batch);
        return;
    }
    SwitchVu1Buffer();
    s32 size = WriteVifUnpackHeader(&g_vifPacketWriter, VIF_UNPACK_V4_32, VERTEX_BATCH_HEADER_QUADS, 0);
    VifPacketWriter::Copy(&g_vifPacketWriter, batch, size);
    WriteVifMscal(&g_vifPacketWriter, g_batchTransformProgram);
    switch (batch->material->kind) {
    case MATERIAL_KIND_UNLIT:
    case MATERIAL_KIND_SKY:
    case MATERIAL_KIND_OVERLAY:
    case MATERIAL_KIND_WARP_PAGE:
        BuildUnlitVertexPacket(batch);
        break;
    case MATERIAL_KIND_LIT:
        BuildLitVertexPacket(batch);
        break;
    }
    ResetVertexBatch(batch);
}

// Sets the position, the color and the texture coordinates of the vertices that follow.
void SetVertexPosition(VertexBatch* batch, const Vec4* position)
{
    batch->current.pos.x = position->x;
    batch->current.pos.y = position->y;
    batch->current.pos.z = position->z;
}

void SetVertexColor(VertexBatch* batch, const Rgba* color)
{
    batch->current.color = *color;
}

void SetVertexTexCoord(VertexBatch* batch, Point2* texCoord)
{
    batch->current.texCoord = *texCoord;
}

// The most vertices of a batch: fewer in a lit one, whose vertices take more VU memory.
#define VERTEX_BATCH_MAX_LIT 80
#define VERTEX_BATCH_MAX_UNLIT VERTEX_BATCH_VERTEX_CAPACITY

// Adds the current vertex to the batch; with noDraw no triangle ends at it, as at the first two of a new strip. A full
// batch is sent, and its last two vertices start the next one, so that the strip goes on; the color of the vertices
// that follow is then white again (SetVertexBatchMaterial).
void AddVertex(VertexBatch* batch, s32 noDraw)
{
    batch->current.noDraw = noDraw;
    s32 count = batch->vertexCount;
    s64 max = batch->material->kind == MATERIAL_KIND_LIT ? VERTEX_BATCH_MAX_LIT : VERTEX_BATCH_MAX_UNLIT;
    batch->vertex[count++] = batch->current;
    batch->vertexCount = count;
    if (count == max) {
        BatchVertex lastTwo[2];
        Material* material = batch->material;
        CopyMemory(lastTwo, &batch->vertex[batch->vertexCount - 2], sizeof(lastTwo));
        FlushVertexBatch(batch);
        SetVertexBatchMaterial(batch, material);
        CopyMemory(batch->vertex, lastTwo, sizeof(lastTwo));
        batch->vertexCount = ARRAY_COUNT(lastTwo);
    }
}
