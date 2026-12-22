// SPDX-License-Identifier: CC0-1.0
// A timeline of Mz. Ruby's fight: the notes she casts and the windows Sly answers in, by the bars and
// beats of her music. The level's script fills it.
#ifndef MZ_RUBY_TIMELINE_H
#define MZ_RUBY_TIMELINE_H

#include "base_object.h"

struct MzRubyBoss;

struct MzRubyTimelineEntry {
    s32 kind;               // MzRubyTimelineEntryKind (boss_stage.h)
    s32 bar;                // when it is due, from the timeline's start
    f32 beat;
    s32 value;              // a note's MzRubyNote, a script event's value
};

struct MzRubyTimeline : BaseObject {
    s32 entryCount;
    MzRubyTimelineEntry* entries; // in the order they are due
    s32 nextEntry;
    MzRubyBoss* boss;
    s32 barOffset;          // her bar when the timeline started
};

typedef char check_MzRubyTimeline[sizeof(MzRubyTimeline) == 0x48 ? 1 : -1];

#endif
