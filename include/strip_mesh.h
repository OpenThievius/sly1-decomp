// SPDX-License-Identifier: CC0-1.0
// The three records QueueMeshStrip(mesh, strip, a, b, n, node) takes (texture_upload.cpp; QueueNodeLink
// takes the node too), which BuildStripMeshPacket and BuildLitStripMeshPacket (placed_object_model.cpp) pass it: a mesh,
// one of its strips and a node its hook gives. They are filled by their callers' data, so they
// are named by what they hold and where the code reads them. Written for this project from
// what retail's code does (matching/build/swarm/st3/groups.tsv, g1864, g1865, g1868).
#ifndef STRIP_MESH_H
#define STRIP_MESH_H

#include "common.h"
#include "cursor_animator.h"
struct CursorHook;      // placed_model_parts.h

// The node, parameter 5, is a cursor animator's cursor (AnimCursor): QueueMeshStrip tests its
// flag 1, multiplies the strip's stride by its frame and links a FrameLink to its list,
// QueueNodeLink links one too. A strip, parameter 1, is a FrameSource (an element of the
// mesh's array at 0x1C): its stride is the quadwords of one frame.

// The mesh, parameter 0.
struct StripMesh {
    u8 kind;                // 0x00: BuildStripMeshPacket, BuildLitStripMeshPacket
    u8 mode;                // 0x01
    u8 pad02[0x04 - 0x02];
    u8 color[4];            // 0x04
    u8 pad08[0x0C - 0x08];
    s32 flags;              // 0x0C: QueueMeshStrip tests 0x10000000
    u8 pad10[0x18 - 0x10];
    s32 nstrips;            // 0x18: BuildStripMeshPacket, BuildLitStripMeshPacket
    FrameSource* strips;    // 0x1C
    s32 frameCount;         // 0x20: the frames of a strip; its end is base + frameCount * stride quadwords
    CursorHook* hook;       // 0x24: an object whose first slot gives the node (CursorHook, placed_object_model.cpp)
};

#endif
