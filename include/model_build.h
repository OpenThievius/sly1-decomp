// SPDX-License-Identifier: CC0-1.0
// The records the placed objects' model builders and attachments read (placed_object_model.cpp,
// and the declarations of game_progress.cpp, whose range holds the same prototypes): a strip's
// extra pointers, the attachment block and a part's packets. The parts, their strips, outlines
// and link records are model_part.h's.
#ifndef MODEL_BUILD_H
#define MODEL_BUILD_H

#include "common.h"
#include "placed_object.h"
#include "packet_writer.h"
struct Oscillator;      // oscillator.h

// The extra streams a linked part's strip has pointers for (StripExtra).
#define STRIP_EXTRA_STREAM_CAPACITY 4

// A linked part's pointers into a strip's packets (ModelStrip::extra), moved with the packets.
struct StripExtra {
    Vec4* positions;        // the strip's vertex positions in its packet (an oscillator reads them)
    DmaRefAddress* secondStreamTags[STRIP_EXTRA_STREAM_CAPACITY]; // per extra stream, the DMA reference tag of its second stream's input (WriteVifUnpack); an oscillator points it at its positionFrames
    DmaRefAddress* firstStreamTags[STRIP_EXTRA_STREAM_CAPACITY]; // the same for the first stream; an oscillator points it at its texCoordFrames
    u8* streamData[STRIP_EXTRA_STREAM_CAPACITY]; // per extra stream, its unpacked vertex data (ReserveVifUnpack)
};

struct ParentFrame { Mat3 rot; Vec4 pos; };

#endif
