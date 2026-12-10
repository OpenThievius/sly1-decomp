// SPDX-License-Identifier: CC0-1.0
// The consumer's view of a StreamReader (stream_reader.h), the first parameter of PumpStreamReader
// (PumpStreamReader) and ConsumeStreamBytes (ConsumeStreamBytes, placed_object.cpp): its source kind and the three
// fields that say which bytes are ready. FeedMovieDecoder (movie_player.cpp) reads one. Written for this project
// from what retail's code does (matching/build/swarm/st3/groups.tsv, g1249).
#ifndef STREAM_READER_WINDOW_H
#define STREAM_READER_WINDOW_H

#include "common.h"

struct StreamReaderWindow {
    s32 sourceKind;         // 0x00: PumpStreamReader
    u8 pad04[0x18 - 0x04];
    s32 readyLength;        // 0x18: FeedMovieDecoder
    s32 readyStart;         // 0x1C
    s32 usedLength;         // 0x20: ConsumeStreamBytes, FeedMovieDecoder
    s32 remaining;          // 0x24: bytes still to read (PAL's FeedMovieDecoder stops at 0)
};

#endif
