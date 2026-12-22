// SPDX-License-Identifier: CC0-1.0
// What an oscillator needs of a strip's packets, and the frame the draw methods take a model's bones in.
#ifndef MODEL_BUILD_H
#define MODEL_BUILD_H

#include "common.h"
#include "placed_object.h"
#include "packet_writer.h"
struct Oscillator;      // oscillator.h

// The oscillator frames a strip has room for (OSCILLATOR_FRAME_CAPACITY).
#define STRIP_OSCILLATION_FRAME_CAPACITY 4

// An oscillated part's pointers into a strip's packets (ModelStrip::oscillation), moved with the packets. For each
// oscillator frame: the DMA references the oscillator points at its frames (AttachPartToOscillator), which
// displace the positions and the texture coordinates, and the terms of each vertex they are multiplied by.
struct StripOscillation {
    Vec4* positions;        // the strip's vertex positions
    DmaRefAddress* positionFrameTags[STRIP_OSCILLATION_FRAME_CAPACITY];
    DmaRefAddress* texCoordFrameTags[STRIP_OSCILLATION_FRAME_CAPACITY];
    u8* vertexTerms[STRIP_OSCILLATION_FRAME_CAPACITY]; // a quadword a vertex (RefreshOscillatorVertexTerms)
};

struct ParentFrame { Mat3 rot; Vec4 pos; };

#endif
