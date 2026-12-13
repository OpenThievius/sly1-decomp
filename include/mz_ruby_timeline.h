// SPDX-License-Identifier: CC0-1.0
// Class 0x90 (descriptor g_mzRubyTimelineClass, 0x48 bytes), a direct child of 0x01: a timeline of Mz. Ruby's
// fight, the notes she plays and the windows Sly answers in, by bar and beat of her beat clock
// (MzRubyTimelineEntryKind, boss_stage.h). Written for this project from what retail's code does
// (matching/config/us/classes.tsv). Fields follow the parent's 0x34 bytes; pads keep each at its retail
// offset.
#ifndef MZ_RUBY_TIMELINE_H
#define MZ_RUBY_TIMELINE_H

#include "base_object.h"

// A 16-byte entry of the timeline (AppendMzRubyTimelineEntry adds one).
struct TimelineEntry {
    s32 kind;               // 0x00: its MzRubyTimelineEntryKind
    s32 bar;                // 0x04: the bar it is due at, against MzRubyBoss::bar plus barOffset
    f32 beat;               // 0x08: the beat in that bar, against MzRubyBoss::barPosition
    s32 value;              // 0x0C: a MzRubyNote for a note, the event's value for a script event
};

struct MzRubyBoss;

// 0x90: InitMzRubyTimeline allocates its 0xC00-byte table of entries, StartMzRubyTimeline finds
// Mz. Ruby (class 0x13) in the level.
struct MzRubyTimeline : BaseObject {
    s32 entryCount;         // 0x34
    TimelineEntry* entries; // 0x38: entryCount entries (0xC00 bytes)
    s32 nextEntry;          // 0x3C: the next entry due (RunDueMzRubyTimelineEntries)
    MzRubyBoss* boss;       // 0x40: Mz. Ruby
    s32 barOffset;          // 0x44: her bar when the timeline (re)started, added to an entry's bar

    TimelineEntry* Cur() { return &entries[nextEntry]; }
};

typedef char check_MzRubyTimeline[sizeof(MzRubyTimeline) == 0x48 ? 1 : -1];

void InitMzRubyTimeline(MzRubyTimeline* self);  // init method
void StartMzRubyTimeline(MzRubyTimeline* self); // start method

#endif
